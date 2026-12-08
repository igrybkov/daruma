# Contributing to Daruma

Thank you for helping. This guide is written for coding agents first and
for people second. Both follow the same steps. An agent should read
[AGENTS.md](AGENTS.md) too: it has the architecture, the commands and the
pitfalls in short form.

This repository is a starting point. Diverge from it as far as you like.
Send back what others could use: a persona, a room, an app, a module, a
board, a fix.

## Setup

You need git, [uv](https://docs.astral.sh/uv/), a C++17 compiler, SDL2
and ffmpeg. On macOS:

```sh
brew install uv sdl2 ffmpeg
```

On Debian or Ubuntu, install uv, then:

```sh
sudo apt-get install build-essential libsdl2-dev ffmpeg
```

You don't install ESPHome by hand. `make setup` installs ESPHome and the
test and lint tools from `uv.lock` into `.venv`. The ESPHome version lives
in `pyproject.toml` (the `esphome` dependency group). `uv run` syncs
`.venv` before it runs anything, so you can skip this step too.

Every task has a make goal. `make` alone lists them, with their
variables. Each goal runs a short command or two; `make -n <goal>`
prints them, for a machine without make. macOS's own make works.
`.python-version` pins the Python the tests and builds use (3.14). The
floor is 3.12 (`requires-python`), as ESPHome's.

Fork the repository, clone your fork, and make a branch for your change:

```sh
git clone https://github.com/<you>/daruma && cd daruma
git switch -c my-change
```

Install the hooks once. On every commit they format and lint what you
changed, check its complexity, and check the commit message (see
[Lint and format](#lint-and-format) and [Commits](#commits)):

```sh
uvx pre-commit install
```

To try your change on a real device, point the device file at your fork
and branch. Commit first: ESPHome fetches by ref.

```yaml
substitutions:
  daruma_url: https://github.com/<you>/daruma
  daruma_ref: my-change
```

## Repository layout

| Path | What |
|---|---|
| `packages/` | ESPHome packages: boards, `core.yaml`, `persona_*.yaml`, apps, `menu.yaml`, `pomodoro.yaml`, `prompts.yaml` |
| `src/esphome/components/` | ESPHome components. `daruma/` is the hub; `daruma/registry.py` holds the states and the build checks. `daruma_*` are personas and modules. |
| `pixel/` | the pixel art, drawn at build time. uv workspace members: `daruma-pixel/` (the drawing layer), `shapes-*/` (pets, rooms, plants, office) and `persona-*/` (one per persona) |
| `art/` | picture sets for `daruma_images` |
| `examples/` | `box3.yaml` (a device), `desktop.yaml` (a window on a computer), build variants |
| `demos/` | the desktop test harness, scenarios, the GIF recorder, pytest tests |
| `tests/` | host tests in Python and C++, and golden pictures |
| `docs/` | manuals: install, customize, testing, prompts, architecture; `docs/agents/` holds agent playbooks |
| `blueprints/` | Home Assistant blueprints |

How the parts fit: [docs/architecture/](docs/architecture/README.md).

## Add a persona

Follow [docs/agents/new-persona.md](docs/agents/new-persona.md). It works
for people too. To contribute the persona, also:

1. Give the persona package a `PERSONA = Spec(...)` (pixel art only; see
   `pixel/daruma-pixel/src/daruma_pixel/personas.py`). Nothing else lists
   it: the persona is found in the `daruma_personas` namespace.
2. Add `packages/persona_<name>.yaml`. Copy the header comment style of
   the others.
3. Add the package to `examples/box3.yaml` and `examples/desktop.yaml`.
4. Record its GIFs: `highlight`, `emotions`, `activities`, `tour`, `apps`
   and `prompts`.
5. Add its `highlight` GIF to the README grid, and a section to
   [docs/gallery.md](docs/gallery.md).
6. Add its golden pictures for the `tour`, `emotions` and `activities`
   scenarios: `make update-golden CONFIRM=1 PERSONA="<Name>"
   SCENARIO=tour,emotions,activities`.
7. Compile `examples/box3.yaml` and put the flash size before and after
   in the pull request.

## Add an app

An app is a C++ class with its own screen, registered by a module.
[src/esphome/components/daruma_weather](src/esphome/components/daruma_weather/) and
[packages/app_weather.yaml](packages/app_weather.yaml) are a compact
model: one component, one package, one theme. Read
[customize.md, Apps](docs/customize.md#apps) first.

1. Add the component and the package.
2. Give every setting an option with a default. Don't hardcode entity
   ids, times or colors.
3. Use the theme keys, so the app fits every persona's theme.
4. Add a step for it to a scenario, and a pytest test in
   `demos/test_daruma.py` that taps through it.
5. Add it to `examples/box3.yaml` and the app table in
   [docs/customize.md](docs/customize.md#apps).

## Add a module

A module adds states, actions, buttons, bindings or a progress source.
Many need only YAML. See
[customize.md, Your own module](docs/customize.md#your-own-module) and
[Modules](docs/architecture/modules.md).

- A new state needs a `fallback:`, so every persona can show it.
- A new state needs a step in a showcase scenario
  (`demos/scenarios/emotions.yaml` or `activities.yaml`).
  `test_showcase_covers_every_state` fails until it has one.
- Document new keys in [docs/customize.md](docs/customize.md).

## Tests

Run all four before you open a pull request. Run them from the
repository root. [docs/testing.md](docs/testing.md) explains each.

```sh
make test-py        # 1. Host tests in Python: registry, build checks, pixel art, layout
make test-cpp       # 2. Host tests in C++: gestures, layout, prompts, pomodoro rules, agenda, weather
make golden         # 3. Golden pictures: the scenario files, on the desktop build
make test-screens   # 4. Screen tests in Python on the desktop build
```

`make test` runs 1 and 2. `make screens` runs 3 and 4 in one pytest run. `make check`
runs everything CI blocks on: the four tests, complexity, clang-tidy,
the config of every example and the box3 compile.

- `DARUMA_SKIP_PERSONAS=1` skips the persona tests in step 1 while
  you work. Run the full set before you finish.
- pytest runs one worker per CPU (`-n auto`, set in pyproject.toml).
  Pass `PYTEST_ARGS="-n 0"` to run one test at a time. `make gifs`
  records up to 4 GIFs at a time; `JOBS=1` records one at a time.
- `PERSONA=` and `SCENARIO=` narrow the golden check:
  `make golden PERSONA=Eyes SCENARIO=tour`.
- Every device listens on a free API port, so runs never clash on ports.
  If another run uses the same scratch folder, pass
  `DARUMA_WORK=/tmp/mine` to make. pytest and record.py both use it.
- Steps 3 and 4 give the same pictures on macOS and Linux.
  `make docker-test` runs them in Ubuntu 24.04, as CI does.
- pytest collects each `tests/test_*.cpp` as one test (`tests/conftest.py`).
  A new file needs no list entry. Run one with
  `uv run pytest tests/test_layout.cpp`.

## Lint and format

The pre-commit hooks run these on the files you change. The versions
live in [.pre-commit-config.yaml](.pre-commit-config.yaml); CI runs the
same hooks.

| Tool | Checks | Config |
|---|---|---|
| ruff | Python lint and format | `pyproject.toml` |
| clang-format | C and C++ format, in ESPHome's style | `.clang-format` |
| complexipy | Python cognitive complexity, at most 15 per function | `pyproject.toml`, `complexipy-snapshot.json` |
| lizard | C and C++ cyclomatic complexity, at most 15 per function | `whitelizard.txt` |
| clang-tidy | C++ bugs and slow code, not in the hooks | `.clang-tidy` |

To run them on every file:

```sh
make format       # ruff and clang-format; they fix files in place
make complexity   # complexipy and lizard
make lint         # both: every hook, as on a commit
make tidy         # clang-tidy on the host tests and the headers they include
```

The commits that formatted the whole code base are in
`.git-blame-ignore-revs`. To make `git blame` skip them:
`git config blame.ignoreRevsFile .git-blame-ignore-revs`.

Keep new functions under the complexity limits. Split a function that
grows past them. Don't add it to the baseline:
`complexipy-snapshot.json` and `whitelizard.txt` list only the
functions that were over the limit when the checks came in. When you
bring one under the limit, drop its entry (for complexipy, run
`uvx complexipy --snapshot-create`).

## Pull requests

Show a preview of the change in the pull request itself. A reviewer
should see what changed without a checkout and without opening a CI run.
The [template](.github/pull_request_template.md) has a place for the
pictures.

- Pick the pictures that tell the story: each new screen or look once,
  and before and after for a picture whose change is the point.
- Keep it short. About six pictures is right for most changes. A big
  change can take a dozen, never every picture it touches.
- Leave out pictures that moved only as a side effect, such as golden
  pictures that shift with the random stream. Say in one line how many
  moved and why.
- Many pictures of one kind, such as every emotion of a new persona: one
  contact sheet or the CI preview GIF.
- Link pictures from the branch by commit, so the link outlives later
  pushes:
  `![Idle](https://github.com/<owner>/daruma/raw/<sha>/tests/golden/<persona>/tour/idle.png)`.
  For the "before" picture, use the commit on main.
- A picture that is not committed, such as a GIF from the CI previews,
  goes in by drag and drop in the GitHub editor.
- When nothing on screen changes, say so in one line.
- After a push that changes a shown picture, update the description.

## CI

GitHub Actions runs [ci.yml](.github/workflows/ci.yml) on every pull
request and on every push to main. A new push to a pull request cancels
its old run.
[conventional-commits.yml](.github/workflows/conventional-commits.yml)
checks the pull request title. Each job runs all its checks, even after
one fails, and fails at the end.

| Job | What it runs |
|---|---|
| Host tests (Python pinned) | test 1 above on the pinned Python, then test 2 |
| Host tests (Python 3.12) | test 1 above on Python 3.12 |
| Lint | `gitlint` on each commit of the pull request; ruff, clang-format, complexipy, lizard; clang-tidy on the host tests and the headers they include |
| ESPHome | `make config` (every file in `examples/`), then `esphome compile examples/box3.yaml`; the flash size goes in the job summary |
| Screen tests (golden pictures, pytest) | test 3 and test 4 above, in two jobs side by side; "Screen tests" passes when both do |
| Coverage (host tests, golden pictures, screen tests) | the tests again, measuring which lines they run |
| Coverage report | joins that data; on a pull request, posts a coverage comment and checks the coverage rules |
| Previews (standard, wide-square) | demo GIFs and contact sheets, uploaded as artifacts; two jobs side by side |
| Pull request title | the title is a Conventional Commit |

The examples fetch Daruma with git. In CI they fetch the checkout under
test, not main. To do the same on your machine, commit first, then:

```sh
make config                 # every example; or EXAMPLE=box3
make compile                # examples/box3.yaml
```

Both point a local branch `ci-head` at your commit (`BUILD_REF=` picks
another name) and build from it. An uncommitted change is not in the
build. Both need `examples/secrets.yaml`. They write it with
`make secrets`: placeholder Wi-Fi keys from `secrets.example.yaml` and a
random API key. It never overwrites the file. CI copies
`secrets.ci.yaml` instead: its fixed public key lets the compiler cache
reuse `main.cpp`. Never flash a build with either.

The coverage rules: at least 80% of the lines a pull request changes
must run in the tests, and no total may fall more than 0.5 points below
main's. For Python, only the host tests count. Builds run the config
checks and code generation without a test checking them.
[Coverage](docs/testing.md#coverage) explains the rules and the comment.

When a screen test fails, the job uploads its frames, diffs and logs as
an artifact, with expected, actual and diff side by side. Download it
from the run's summary page.

Every run also records preview GIFs: `highlight`, `work`, `emotions`
and `activities` for every persona, and `highlight` on the wide and
square screens. Each scenario gets a contact sheet. A pull request gets one comment that links to
the run's artifacts (`preview-standard`, `preview-wide-square`). Pull
request artifacts stay 14 days, main's stay
90. The GIFs come from the desktop build of the same packages. So they
match the device's screens, but they are not recorded on the ESP32.

## Releases

[release-please](https://github.com/googleapis/release-please) makes
the releases. You don't tag by hand.

1. On every push to main, it reads the commits since the last release.
2. It opens or updates a release pull request. That pull request
   updates `CHANGELOG.md` and the version in `pyproject.toml`.
3. When the owner merges it, release-please tags `v<version>` and
   publishes a GitHub release with the same notes.

A release has no firmware files. Each device builds its own firmware
from the packages, with its own personas and secrets. Pin a device to a
release with `daruma_ref: v0.1.0`.

## Golden pictures and frames

Golden pictures live in `tests/golden/<persona>/<scenario or test>/`.
When a check fails, it writes the actual and expected pictures, a diff
and a GIF of the run to the test's tmp folder.

If the change is on purpose, accept the new pictures:

```sh
make update-golden CONFIRM=1 PERSONA="<Name>" SCENARIO=tour
```

Without `CONFIRM=1` it refuses, so a typo can't rewrite every picture.

Then look at every new picture. A passing test only says the picture
is the same as before. It can't say the picture looks right.

- Open each changed golden picture up close.
- For a recorded GIF, open the frames in `<out>/runs/<persona>-<scenario>/`.
  Look at some from each caption.
- Check: limbs attached, nothing floating, the outline closed, props in
  place, text inside its box, eyes readable at 1x.
- For pixel art, also look at `sheet.png` from the preview:
  `uv run python -m daruma_pixel.personas /tmp/p <name>`.

Commit the GIFs and golden pictures with the change that made them.

## Privacy

This is a public repository. Demo data is made up.

- No real names of people or pets, no real calendars, tasks, addresses,
  IP addresses, host names, entity ids from your home, emails or tokens.
  This holds for code, docs, demos, tests, pictures and commit messages.
- Keep your own personas and settings in a repository of your own. See
  [docs/private-packages.md](docs/private-packages.md).
- Before you push, search your change:

  ```sh
  git diff main --stat
  git diff main | grep -nIE "@[A-Za-z0-9.-]+\.[a-z]{2,}|[0-9]{1,3}(\.[0-9]{1,3}){3}"
  ```

## Names

- **Persona**: one swappable look of the device. Use this word in code,
  YAML keys, docs and commits.
- **The device**: the hardware that runs Daruma. In prose, call it that.
- **Daruma**: the framework. The default persona is also a daruma doll;
  its id is `daruma_doll`.
- Don't invent other names for the device or for personas.
- "character" means text length only.

## Commits

- One logical change per commit. A commit builds and passes the tests.
- Subject in the
  [Conventional Commits](https://www.conventionalcommits.org/) style, in
  plain English: `feat(pixel): a parrot persona on a perch`,
  `fix(prompts): long titles wrap inside the card`. Common scopes:
  `core`, `pixel`, `apps`, `prompts`, `menu`, `pomodoro`, `demos`,
  `docs`.
- The pull request title follows the same format.
- A pull request lands on main with a merge commit. Every commit keeps
  its place in the history, and release-please writes one changelog line
  for each `feat` and `fix` commit. So each commit must stand on its own
  and tell a reader what changed. Fold fix-ups into the commit they fix
  (`git commit --fixup`, then `git rebase -i --autosquash`) before the
  pull request is ready.
- Stacked pull requests: merge the base first. The next one then
  targets main and merges as it is, with no rebase.
- gitlint checks the format ([.gitlint](.gitlint)): locally after
  `uvx pre-commit install`, and in CI. To check your branch by hand:
  `uvx --from gitlint-core==0.19.1 gitlint --commits origin/main..HEAD`.

The type sets the next version. Before 1.0.0:

| Type | Use it for | Next release |
|---|---|---|
| `feat` | a new persona, app, option or state | minor: 0.1.0 to 0.2.0 |
| `fix` | a bug fix | patch: 0.1.0 to 0.1.1 |
| `perf` | faster or smaller, same behavior | patch |
| `revert` | undo an earlier commit | patch |
| `docs`, `style`, `refactor`, `test`, `build`, `ci`, `chore` | everything else | no release on its own |

A breaking change adds `!` after the type (`feat(core)!: ...`) or a
`BREAKING CHANGE:` line in the body. Before 1.0.0 it bumps the minor
version.
- The body says why, and what a reader can't see in the diff.
- Sign your commits if you can (`git commit -S`).
- Code comments explain the code on their own. They don't cite tickets,
  plans or conversations.

## Docs style

Short sentences. Plain verbs. One idea per sentence. No em dashes. Write
for a reader who is tired and wants the next step.

## Pull request checklist

- [ ] The four tests pass (`make test screens`).
- [ ] I looked at every changed picture and frame up close.
- [ ] New states have a fallback and a showcase step.
- [ ] New options have defaults, and docs/customize.md lists them.
- [ ] A new persona is in both examples, the README grid and the gallery,
      with golden pictures and its flash size.
- [ ] No private data (see [Privacy](#privacy)).
- [ ] The description says what changed and why, with a GIF if it shows
      on screen.
