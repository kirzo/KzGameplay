// Copyright 2026 kirzo

#include "Sensors/KzSensorTags.h"

namespace KzTags::Sensor
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Targeting, "Sensor.Targeting", "The sensor combos pick their targets with: its filters, and its shape unless the attack overrides it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Perception, "Sensor.Perception", "What a character perceives, on while a controller drives it: an AI's StateTree gets it as SensorComponent, and a Look At can look at what it sees.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Spawn, "Sensor.Spawn", "What a Spawn Component with Wait For Sensor waits for before spawning its Auto Spawn Class.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Encounter, "Sensor.Encounter", "What an encounter with Start On Sensor waits for before it starts.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Checkpoint, "Sensor.Checkpoint", "What a checkpoint with Activate On Sensor activates with when the player enters it.");
}
