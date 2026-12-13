import test from "node:test";
import assert from "node:assert/strict";
import { CydPair, ACTIONS } from "../src/state.js";

test("each CYD starts free with independent status", () => {
  const pair = new CydPair();

  assert.equal(pair.statusFor("alex").ownLabel, "FREE");
  assert.equal(pair.statusFor("alex").partnerLabel, "FREE");
  assert.equal(pair.toggle("alex"), true);
  assert.equal(pair.statusFor("alex").ownLabel, "BUSY");
  assert.equal(pair.statusFor("alex").partnerLabel, "FREE");
  assert.equal(pair.statusFor("sam").ownLabel, "FREE");
  assert.equal(pair.statusFor("sam").partnerLabel, "BUSY");
});

test("a partner status cannot be changed from the local device", () => {
  const pair = new CydPair();
  pair.setOwnBusy("sam", true);

  assert.equal(pair.statusFor("alex").partnerBusy, true);
  assert.equal(pair.statusFor("alex").ownBusy, false);
  assert.equal(pair.statusFor("sam").ownBusy, true);
});

test("status subscriptions notify for changed owners only", () => {
  const pair = new CydPair({ alex: true });
  const observations = [];
  pair.subscribe((status) => observations.push(status));

  pair.setOwnBusy("alex", true);
  pair.setOwnBusy("sam", true);

  assert.deepEqual(observations, [
    { alex: true, sam: false },
    { alex: true, sam: true },
  ]);
  assert.throws(() => pair.toggle("partner"), /Unknown CYD device/);
});

test("deck actions map stable BLE button IDs", () => {
  const pair = new CydPair();

  assert.deepEqual(pair.action("3"), ACTIONS[2]);
  assert.throws(() => pair.action(9), /Unknown deck button ID/);
});
