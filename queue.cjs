const fs = require("node:fs");

// A stopped worker keeps its slot until it has released the checkpoint lock.
class TransferQueue {
  constructor(file, changed) {
    this.file = file;
    this.changed = changed;
    this.jobs = new Map();
    this.running = new Set();
    const saved = fs.existsSync(file)
      ? JSON.parse(fs.readFileSync(file, "utf8"))
      : {};
    this.limit =
      Number.isInteger(saved.limit) && saved.limit >= 1 && saved.limit <= 8
        ? saved.limit
        : 2;
    this.paused = !!saved.paused;
    this.order = saved.order || [];
    this.closing = false;
  }
  state() {
    return {
      limit: this.limit,
      paused: this.paused,
      order: this.order.slice(),
      running: [...this.running],
    };
  }
  save() {
    fs.writeFileSync(
      this.file + ".tmp",
      JSON.stringify({
        order: this.order,
        limit: this.limit,
        paused: this.paused,
      }),
      { mode: 0o600 },
    );
    fs.renameSync(this.file + ".tmp", this.file);
  }
  restore() {
    this.order = this.order.filter((id) => this.jobs.has(id));
    this.save();
    this.schedule();
  }
  add(id, worker) {
    this.jobs.set(id, worker);
    if (!this.order.includes(id)) this.order.push(id);
    this.save();
  }
  release(id, remove = false) {
    this.running.delete(id);
    if (remove) {
      this.jobs.delete(id);
      this.order = this.order.filter((key) => key !== id);
      this.save();
    }
    this.schedule();
  }
  schedule() {
    if (this.closing) return;
    const available = this.paused ? 0 : this.limit;
    const priority = this.order.filter(
      (id) => this.running.has(id) || this.jobs.get(id)?.ready(),
    );
    for (const id of priority.slice(available)) {
      if (this.running.has(id)) this.jobs.get(id).yieldSlot();
    }
    for (const id of priority) {
      if (this.running.size >= available) break;
      if (this.running.has(id)) continue;
      const worker = this.jobs.get(id);
      if (worker.start()) this.running.add(id);
    }
    this.changed(this.state());
  }
  configure(action, value, target) {
    if (this.closing) return;
    if (
      action === "limit" &&
      Number.isInteger(value) &&
      value >= 1 &&
      value <= 8
    )
      this.limit = value;
    else if (action === "move") {
      const from = this.order.indexOf(value),
        to = this.order.indexOf(target);
      if (from < 0 || to < 0 || from === to) return;
      this.order.splice(from, 1);
      this.order.splice(to, 0, value);
    } else if (action === "pause") this.paused = true;
    else if (action === "run") {
      this.paused = false;
      for (const job of this.jobs.values()) job.restore();
    } else throw Error("Недопустимая настройка очереди");
    this.save();
    this.schedule();
  }
}
module.exports = TransferQueue;
