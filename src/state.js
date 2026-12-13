export const ACTIONS = Object.freeze([
  Object.freeze({ id: 1, key: "chatgpt", label: "ChatGPT" }),
  Object.freeze({ id: 2, key: "claude", label: "Claude" }),
  Object.freeze({ id: 3, key: "desk", label: "Writing Desk" }),
  Object.freeze({ id: 4, key: "screenshot", label: "Screenshot" }),
]);

export class CydPair {
  #status;
  #listeners;

  constructor(initialStatus = {}) {
    this.#status = {
      alex: Boolean(initialStatus.alex),
      sam: Boolean(initialStatus.sam),
    };
    this.#listeners = new Set();
  }

  statusFor(device) {
    this.#assertDevice(device);
    const ownBusy = this.#status[device];
    const partnerBusy = this.#status[device === "alex" ? "sam" : "alex"];
    return Object.freeze({
      ownBusy,
      partnerBusy,
      ownLabel: ownBusy ? "BUSY" : "FREE",
      partnerLabel: partnerBusy ? "BUSY" : "FREE",
    });
  }

  snapshot() {
    return Object.freeze({ ...this.#status });
  }

  toggle(device) {
    this.#assertDevice(device);
    this.setOwnBusy(device, !this.#status[device]);
    return this.#status[device];
  }

  setOwnBusy(device, busy) {
    this.#assertDevice(device);
    const next = Boolean(busy);
    if (next === this.#status[device]) {
      return;
    }

    this.#status[device] = next;
    for (const listener of this.#listeners) {
      listener(this.snapshot());
    }
  }

  subscribe(listener) {
    this.#listeners.add(listener);
    listener(this.snapshot());
    return () => this.#listeners.delete(listener);
  }

  action(buttonId) {
    const action = ACTIONS.find(({ id }) => id === Number(buttonId));
    if (!action) {
      throw new RangeError(`Unknown deck button ID: ${buttonId}`);
    }
    return action;
  }

  #assertDevice(device) {
    if (device !== "alex" && device !== "sam") {
      throw new RangeError(`Unknown CYD device: ${device}`);
    }
  }
}
