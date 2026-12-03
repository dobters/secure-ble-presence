#include "distance_sensor.h"
#include "rssi_sensor.h"

#include <cassert>
#include <cmath>

using esphome::secure_ble_presence::DistanceModel;
using esphome::secure_ble_presence::DistanceSensor;
using esphome::secure_ble_presence::RssiSensor;

namespace {

void expect_near(float actual, float expected) { assert(std::fabs(actual - expected) < 0.001f); }

void test_rssi() {
  RssiSensor raw;
  RssiSensor smoothed;
  raw.configure(1000, 5000, 1.0f);
  smoothed.configure(1000, 5000, 0.3f);

  for (auto *sensor : {&raw, &smoothed}) {
    sensor->sample(-80, 0);
    sensor->tick(0);
    sensor->sample(-75, 100);
    sensor->tick(100);
    sensor->sample(-70, 200);
    sensor->tick(1000);
    sensor->sample(-60, 2000);
    sensor->tick(2000);
    sensor->tick(6000);
    assert(sensor->publications.size() == 3);
    sensor->tick(7000);
    assert(std::isnan(sensor->publications.back()));
    sensor->tick(8000);
    assert(sensor->publications.size() == 4);
    sensor->sample(-90, 8100);
    sensor->tick(8100);
    expect_near(sensor->publications.back(), -90);
    sensor->reset();
    assert(std::isnan(sensor->publications.back()));
    sensor->sample(-40, 8200);
    sensor->tick(8200);
    expect_near(sensor->publications.back(), -40);
  }

  expect_near(raw.publications[0], -80);
  expect_near(raw.publications[1], -70);
  expect_near(raw.publications[2], -60);
  expect_near(smoothed.publications[0], -80);
  expect_near(smoothed.publications[1], -77);
  expect_near(smoothed.publications[2], -71.9f);
}

void test_distance_model() {
  DistanceModel defaults;
  expect_near(defaults.estimate(-65), 1);
  expect_near(defaults.estimate(-85), 10);
  assert(std::isnan(defaults.estimate(NAN)));
  assert(std::isnan(defaults.estimate(-10000)));

  DistanceModel one_point;
  one_point.add_point(-73, 8);
  expect_near(one_point.estimate(-73), 8);
  expect_near(one_point.estimate(-93), 80);

  DistanceModel table;
  table.add_point(-85, 20);
  table.add_point(-73, 8);
  table.add_point(-65, 3);
  expect_near(table.estimate(-79), 14);
  expect_near(table.estimate(-69), 5.5f);
  expect_near(table.estimate(-105), 200);
  expect_near(table.estimate(-45), 0.3f);
  expect_near(table.estimate(-85.00001), table.estimate(-84.99999));
  expect_near(table.estimate(-65.00001), table.estimate(-64.99999));
}

void test_distance_requires_authentication_and_fresh_rssi() {
  DistanceSensor distance;
  distance.sample(-65, 0);
  distance.tick(0);
  assert(distance.publications.empty());
  distance.authentication_changed(true);
  distance.tick(1000);
  assert(distance.publications.empty());
  distance.sample(-65, 1000);
  distance.tick(1000);
  expect_near(distance.publications.back(), 1);
  distance.authentication_changed(false);
  assert(std::isnan(distance.publications.back()));
  distance.authentication_changed(true);
  distance.sample(-65, 2000);
  distance.tick(2000);
  expect_near(distance.publications.back(), 1);
  distance.tick(7000);
  assert(std::isnan(distance.publications.back()));
}

}  // namespace

int main() {
  test_rssi();
  test_distance_model();
  test_distance_requires_authentication_and_fresh_rssi();
}
