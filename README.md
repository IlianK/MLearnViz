# LearnViz

A desktop app (Qt Widgets, C++17) that shows how machine learning algorithms
learn. Place points on a plane and watch a model take shape, one small step at
a time, with the pseudocode following along. Some points are held back as a
test, so you can see when a model understands the data and when it only
memorises it. All algorithms are written from scratch, without any machine
learning library.

![A decision tree trying out a split, with the pseudocode drawer open](docs/images/single-view.png)

## Features

- Ten learners in three groups: regression, classification and clustering
- 14 kinds of generated points, in three sizes and with adjustable noise
- Add, move and erase points; a finished model adapts immediately
- 30% of the points are only used for testing and drawn as rings
- A chart of the error while the model learns
- A chart of the error for every complexity setting, which shows overfitting at a glance
- Ridge and lasso penalties, and learning rates that are too small or too big
- Play, pause, single step and restart, with adjustable speed
- Real training time, independent of the animation speed
- Pseudocode drawer that follows the running algorithm line by line
- **Race:** two algorithms, or the same one with two settings, side by side
- **Compare all:** every algorithm for the task at once, ranked at the end
- Runs on Qt 5.15 and Qt 6, on Linux with X11 or Wayland

## Algorithms

| Algorithm | Regression | Classification | How it learns |
|---|---|---|---|
| **Linear / Logistic Regression** | ✓ | ✓ | Gradient descent with momentum on a polynomial |
| **Decision Tree** | ✓ | ✓ | Splits the plane again and again where it helps most |
| **Random Forest** | ✓ | ✓ | Averages many trees, each grown on a random sample |
| **Gradient Boosting** | ✓ | ✓ | Adds small trees, each correcting the ones before |

| Algorithm | Clustering |
|---|---|
| **k-Means** | Moves k centres until every point belongs to the nearest one |
| **DBSCAN** | Connects points in dense areas; the rest is noise |

## Build and run

Requires CMake and Qt 5.15 or Qt 6 (Widgets); tested with Qt 5.15 and Qt 6.4.
CMake uses Qt 6 when it is installed, otherwise Qt 5. On Ubuntu / Pop!_OS,
install one of:

```bash
sudo apt install cmake g++ qt6-base-dev
```

```bash
sudo apt install cmake g++ qtbase5-dev
```

Then build and run:

```bash
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release -j
./build/Release/LearnViz
```

Or open `CMakeLists.txt` in Qt Creator.

On a Wayland desktop the Qt 5 build runs through XWayland, which avoids
harmless but noisy Qt warnings. Use `./build/Release/LearnViz -platform wayland`
to run natively.

## Using it

### The points

Pick a **dataset** in the toolbar: it is generated right away, and **Generate**
makes a new one of the same kind. The **size** dropdown offers 40, 100 and 250
points. **Noise** in the sidebar sets how messy they are.

Click on the plane to add points, or hold the button and drag to add several.
Drag a point to move it, and right-click to erase. **Click** in the sidebar
chooses what a left click adds. **Clear** removes all points.

Filled points are for training, rings are for testing. New points become test
points at random, about 3 in 10. The algorithms never see them.

### Learning

1. Pick an algorithm in the sidebar.
2. Set it up with the sliders above the plane. Hover over one for an explanation.
3. Use the toolbar:

| Control | What it does |
|---|---|
| **Play** / **Pause** | Start or stop the animation |
| **Step** | Perform exactly one step |
| **Restart** | Forget what was learned and keep the points |
| **Speed** | Animation speed, from 5 to 20,000 steps per second |

Once a model is finished, changing a setting or a point trains it again at
once, without animation.

Linear and logistic regression show their first 30 epochs line by line. After
that, one step covers one or more whole epochs, because less and less changes.

### Reading the numbers

| Value | Meaning |
|---|---|
| **Error** (regression) | Average squared distance between points and curve |
| **Error** (classification) | Share of points on the wrong side of the border |
| **Silhouette** (clustering) | From -1 to 1: high if clusters are tight and far apart. Noise counts as 0 |
| **Training time** | Real time to learn these points, without drawing (median of several runs) |

The right chart trains a model for every value of the first slider. Click in
it to choose a value. A model that is too simple has a high training and test
error; one that is too complex has a low training error and a high test error.

![A polynomial of degree 13 hits the training points but misses the test points](docs/images/overfitting.png)

### Things to try

- **Overfitting:** Linear Regression on Wave with 40 points. Raise the degree
  to 13, then turn on the ridge penalty.
- **Learning rate:** set it to "Too big" and press Play, then to "Too small".
- **One tree or many:** race a Regression Tree against a Random Forest, both
  with depth 12 and high noise.
- **Bad luck:** k-Means on "Four groups" with 4 clusters and random first
  centres. Change the attempt: about one in four gets stuck in a poor result.
- **The right tool:** compare k-Means and DBSCAN on Rings with 250 points.
  DBSCAN finds both rings, k-Means can't. Don't trust the silhouette here: it
  favours round clusters.

With small datasets the test error depends a lot on chance: 40 points leave
only 12 for testing. For trees it often levels off instead of rising. Use 250
points and high noise to see the effect more clearly.

### Race and Compare all

**Race** shows two algorithms side by side on the points on screen, each with
its own complexity slider. **Compare all** runs every algorithm for the current
task with the settings you chose for it. Click the button again to return to
the single view. The toolbar controls apply to every lane; change points in the
single view.

![Compare all on two spirals: the random forest has the lowest test error](docs/images/compare-all.png)

One shared clock gives every lane the same number of steps per frame. Steps of
different algorithms are not the same amount of work, so finishing first means
little; the training time is the fair measure. When all lanes are done, they
are ranked. **Winner by** chooses how: **Test error** (default), **Training
error** or **Training time**, and **Silhouette** or **Training time** for
clustering.

## Good to know

- Trees look for the split with the lowest squared error. For two classes this
  finds the same splits as the Gini impurity.
- A random forest usually also picks from random features for each split. In
  classification each split gets one of the two directions at random. In
  regression x is the only feature, so the trees only differ in their samples.
- Linear and logistic regression stop after 3,000 epochs at the latest. High
  degrees may not be completely done by then.

## Tests

```bash
ctest --test-dir build/Release --output-on-failure
```

Runs every algorithm on every dataset, also with no points, one point and
many identical points. Checks linear regression against the exact solution,
tree splits against trying all of them, DBSCAN against its definition, and
boosting and silhouette against values worked out by hand. Also checks that
lasso removes weights, that test points have no influence on the model, that
results are repeatable, and that too much complexity raises the test error.

## Project layout

| Path | Contents |
|---|---|
| `learners/` | One class per algorithm, plus `LearnerRegistry` |
| `dataset.*` | Points and the generated datasets |
| `metrics.*` | Errors, silhouette, training time and the complexity sweep |
| `sweeprunner.*` | Runs the sweep in the background |
| `plotview.*` | Drawing and editing the plane, animation timing |
| `chartview.*` | The two charts |
| `parampanel.*` | Sliders for the settings of an algorithm |
| `raceview.*` | Race and Compare all lanes, shared race clock and ranking |
| `codeview.*`, `codedrawer.*` | Pseudocode panel and its sliding drawer |
| `mainwindow.*` | Toolbar, sidebar and switching between views |
| `tests/` | Qt Test suite run by ctest |
| `docs/images/` | Screenshots used in this README |

## Adding an algorithm

1. Subclass `Learner` (`learners/learner.h`). Implement `start()`, `advance()`,
   `pseudocode()`, `params()`, `roundName()` and `modelText()`, plus `predict()`
   or, for clustering, `clusterAt()`, `clusters()` and `clusterCount()`. One
   call to `advance()` does one small piece of work, sets `line` to the
   pseudocode line it executed, counts up `rounds` after each round and calls
   `finish()` at the end. The first setting is the one the right chart varies.
2. Register it in `learners/learnerregistry.cpp`, e.g.
   `entry<KMeans>("KMeans", "k-Means", Task::Clustering)`, and add the files to
   `CORE_SOURCES` in `CMakeLists.txt`. The sidebar, the tests and the Race
   dropdowns pick it up automatically. **Compare all** shows the first four
   algorithms of a task.

## License

LearnViz is free software, licensed under the
[GNU General Public License v3.0](LICENSE). You may use, change and share it;
if you distribute a program based on it, that program must also be released
under the GPLv3 with its source code.
