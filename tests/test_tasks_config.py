"""Host tests of the Tasks component's build side (daruma_tasks/__init__.py):
what to_code hands the C++ list.

    uv run pytest tests/test_tasks_config.py
"""

import asyncio
import unittest

import esphome_components  # noqa: F401
from esphome.components import daruma_tasks as tasks
from test_habitica_config import FakeCodegen


class ToCode(unittest.TestCase):
    def test_the_list_gets_its_font_and_timeout(self):
        fake = FakeCodegen()
        real = tasks.cg
        tasks.cg = fake
        try:
            asyncio.run(tasks.to_code({"id": "dailies_list", "font": "font_small", "timeout": 10000}))
        finally:
            tasks.cg = real
        # Other modules hook into the lists when the build has them.
        self.assertEqual(fake.defines, ["USE_DARUMA_TASKS"])
        self.assertEqual(fake.registered[0][0], "dailies_list")
        self.assertEqual(fake.added, [("set_font", ("var:font_small",)), ("set_timeout", (10000,))])


if __name__ == "__main__":
    unittest.main()
