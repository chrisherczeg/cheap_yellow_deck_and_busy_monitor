import { CydPair } from "./state.js";

const STORAGE_KEY = "cyd-pair-status-v2";
let savedStatus = {};
try {
  const parsedStatus = JSON.parse(localStorage.getItem(STORAGE_KEY) ?? "{}");
  if (parsedStatus && typeof parsedStatus === "object") {
    savedStatus = parsedStatus;
  }
} catch {
  localStorage.removeItem(STORAGE_KEY);
}
const pair = new CydPair(savedStatus);
const deckTemplate = document.querySelector("#deck-template");
const eventList = document.querySelector("#event-list");
const resetButton = document.querySelector("#reset-button");

for (const deck of document.querySelectorAll(".deck")) {
  deck.append(deckTemplate.content.cloneNode(true));
}

function renderAvailability() {
  for (const device of document.querySelectorAll(".device")) {
    const deviceId = device.dataset.device;
    const status = pair.statusFor(deviceId);
    const partnerPanel = device.querySelector(".partner-availability");
    const ownButton = device.querySelector(".my-availability");

    partnerPanel.classList.toggle("busy", status.partnerBusy);
    partnerPanel.classList.toggle("free", !status.partnerBusy);
    partnerPanel.setAttribute("aria-label", `Partner status is ${status.partnerLabel}. Read only.`);
    partnerPanel.innerHTML = `
      <span class="availability-label">PARTNER<br>STATUS</span>
      <span class="availability-status">${status.partnerLabel}</span>
    `;

    ownButton.classList.toggle("busy", status.ownBusy);
    ownButton.classList.toggle("free", !status.ownBusy);
    ownButton.setAttribute("aria-pressed", String(status.ownBusy));
    ownButton.setAttribute("aria-label", `My status is ${status.ownLabel}. Tap to toggle.`);
    ownButton.innerHTML = `
      <span class="availability-label">MY<br>STATUS</span>
      <span class="availability-status">${status.ownLabel}</span>
      <span class="availability-hint">tap to change</span>
    `;
  }
  localStorage.setItem(STORAGE_KEY, JSON.stringify(pair.snapshot()));
}

function addEvent(deviceName, action) {
  eventList.querySelector(".empty-state")?.remove();
  const entry = document.createElement("div");
  entry.className = "event-entry";

  const id = document.createElement("code");
  id.textContent = `BUTTON ${action.id}`;

  const description = document.createElement("span");
  description.textContent = `${deviceName} → ${action.label}`;

  const time = document.createElement("time");
  time.dateTime = new Date().toISOString();
  time.textContent = new Date().toLocaleTimeString([], {
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
  });

  entry.append(id, description, time);
  eventList.prepend(entry);
  while (eventList.children.length > 6) {
    eventList.lastElementChild.remove();
  }
}

pair.subscribe(renderAvailability);

for (const button of document.querySelectorAll(".my-availability")) {
  button.addEventListener("click", () => {
    const deviceId = button.closest(".device").dataset.device;
    pair.toggle(deviceId);
  });
}

for (const button of document.querySelectorAll(".deck-button")) {
  button.addEventListener("click", () => {
    const device = button.closest(".device");
    const deviceName = device.querySelector(".device-heading h2").textContent;
    addEvent(deviceName, pair.action(button.dataset.buttonId));
  });
}

resetButton.addEventListener("click", () => {
  pair.setOwnBusy("alex", false);
  pair.setOwnBusy("sam", false);
  eventList.replaceChildren();
  const empty = document.createElement("p");
  empty.className = "empty-state";
  empty.textContent = "Tap a deck tile to preview its button ID.";
  eventList.append(empty);
});
