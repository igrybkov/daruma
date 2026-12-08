"""Host tests of the Habitica module's build side (daruma_habitica/__init__.py):
what to_code hands the C++ app, and the config it accepts.

    uv run pytest tests/test_habitica_config.py
"""

import asyncio
import unittest

import esphome.config_validation as cv
import esphome_components  # noqa: F401
from esphome.components import daruma_habitica as habitica


class FakeVar:
    """The app's C++ variable: each method call comes back as (name, args)."""

    def __init__(self, id_):
        self.id = id_

    def __getattr__(self, name):
        return lambda *args: (name, args)


class FakeCodegen:
    """The parts of esphome.codegen that to_code calls, recorded."""

    def __init__(self):
        self.defines, self.added, self.registered = [], [], []

    def add_define(self, name):
        self.defines.append(name)

    def new_Pvariable(self, id_):  # noqa: N802 - ESPHome's name
        return FakeVar(id_)

    async def register_component(self, var, conf):
        self.registered.append((var.id, conf))

    async def get_variable(self, id_):
        return f"var:{id_}"

    def add(self, expression):
        self.added.append(expression)


def run_to_code(conf):
    fake = FakeCodegen()
    real = habitica.cg
    habitica.cg = fake
    try:
        asyncio.run(habitica.to_code(conf))
    finally:
        habitica.cg = real
    return fake


class ToCode(unittest.TestCase):
    def test_stats_and_buttons_go_to_the_app_in_order(self):
        conf = {
            "id": "habitica_app",
            "daruma_id": "hub",
            "hp_max": 50.0,
            "hurt_threshold": 1.5,
            "message_seconds": 6,
            "task_lists": "",
            # Out of order, and a stat and a button left out.
            "stats": {"level": "sensor.hero_level", "health": "sensor.hero_health", "inn": "switch.hero_inn"},
            "buttons": {"revive": "button.hero_revive", "potion": "button.hero_potion"},
        }
        fake = run_to_code(conf)
        self.assertEqual(fake.defines, ["USE_API_HOMEASSISTANT_STATES", "USE_API_HOMEASSISTANT_SERVICES"])
        self.assertEqual(fake.registered, [("habitica_app", conf)])
        self.assertEqual(
            fake.added,
            [
                ("set_hub", ("var:hub",)),
                ("set_hp_max", (50.0,)),
                ("set_hurt_threshold", (1.5,)),
                ("set_message_seconds", (6,)),
                ("follow", ("health", "sensor.hero_health")),
                ("follow", ("level", "sensor.hero_level")),
                ("follow", ("inn", "switch.hero_inn")),
                ("add_button", ("potion", "button.hero_potion")),
                ("add_button", ("revive", "button.hero_revive")),
            ],
        )


class HabitsLink(unittest.TestCase):
    """With the Habits app in the build, the app gets the stats row and its replies."""

    CONF = {
        "id": "habitica_app",
        "daruma_id": "hub",
        "hp_max": 50.0,
        "hurt_threshold": 1.0,
        "message_seconds": 6,
        "task_lists": "",
        "stats": {},
        "buttons": {},
    }

    def run_with(self, config, **over):
        real = habitica.CORE.config
        habitica.CORE.config = config
        try:
            return run_to_code(self.CONF | over)
        finally:
            habitica.CORE.config = real

    def test_attaches_the_habits_app(self):
        fake = self.run_with({"daruma_habits": {"id": "habits_app"}})
        self.assertEqual(fake.added[-1], ("attach_habits", ("var:habits_app",)))

    def test_nothing_without_it(self):
        for config in (None, {}, {"daruma_habits": None}):
            fake = self.run_with(config)
            self.assertNotIn("attach_habits", [name for name, _ in fake.added])


class TaskListsLink(unittest.TestCase):
    """With a prefix and Tasks copies in the build, each copy may show Start my day."""

    CONF = HabitsLink.CONF
    run_with = HabitsLink.run_with

    LISTS = {"daruma_tasks": [{"id": "tasks_list"}, {"id": "dailies_list"}]}

    def test_attaches_every_tasks_copy(self):
        fake = self.run_with(self.LISTS, task_lists="todo.hero_")
        self.assertEqual(
            fake.added[-3:],
            [
                ("set_task_lists", ("todo.hero_",)),
                ("attach_list", ("var:tasks_list",)),
                ("attach_list", ("var:dailies_list",)),
            ],
        )

    def test_nothing_without_a_prefix_or_a_copy(self):
        for config, prefix in ((self.LISTS, ""), ({}, "todo.hero_"), ({"daruma_tasks": None}, "todo.hero_")):
            names = [name for name, _ in self.run_with(config, task_lists=prefix).added]
            self.assertNotIn("set_task_lists", names)
            self.assertNotIn("attach_list", names)


class Schema(unittest.TestCase):
    def config(self, **over):
        conf = {
            "stats": {"health": "sensor.hero_health"},
            "buttons": {"potion": "button.hero_potion"},
            "hp_max": 50,
            "hurt_threshold": 1,
            "message_seconds": 6,
        }
        conf.update(over)
        return conf

    def test_a_stat_name_it_does_not_know_fails(self):
        with self.assertRaises(cv.Invalid):
            habitica.CONFIG_SCHEMA(self.config(stats={"strength": "sensor.hero_strength"}))

    def test_an_entity_id_is_checked(self):
        with self.assertRaises(cv.Invalid):
            habitica.CONFIG_SCHEMA(self.config(buttons={"potion": "not an entity"}))

    def test_every_stat_and_button_name_is_known(self):
        stats = {name: f"sensor.hero_{name}" for name in habitica.STATS}
        buttons = {name: f"button.hero_{name}" for name in habitica.BUTTONS}
        self.assertEqual(len(stats), 10)
        self.assertEqual(len(buttons), 4)
        for name in ["health", "class", "inn", "max_health"]:
            self.assertIn(name, habitica.STATS)


if __name__ == "__main__":
    unittest.main()
