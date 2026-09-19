#pragma once

namespace game {

// Empty tag component identifying an entity spawned by SpawnOnClickSystem —
// lets MarkerCleanupSystem recognize "this is a marker, not the player or
// the spinner" without hardcoding entity ids.
struct ClickMarker {};

}
