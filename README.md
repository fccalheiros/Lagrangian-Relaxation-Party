# Lagrangian-Relaxation-Party
A C++ program for solving Rectangular Partitions using Lagrangian Relaxation, which tries to be generic enough that you can easily build your own case.

This code is the result of my master's degree completed more than 20 years ago. Recently during the Pandemic I added Branch & Bound capabilities. It worked but I have to say I'm not a programmer anymore so there will be much better ways to do this.

I now share this code with the aim that students have a starting point and are able to implement a Lagrangian Relaxation for the problem they want, without going through all the challenges that this type of implementation offers.

I have started documenting how to reuse and extend the framework for other combinatorial optimization problems in [How to Extend the Framework](HOW_TO_EXTEND.md).

At the moment, the code is most naturally suited to binary problems with unit coefficients, especially formulations that look like set partitioning, set covering, or packing models. Adapting it to more general integer models may require extending the base classes.

I also have some problems with the code (a program is never truly finished) which I will share here. If you are an enthusiast, feel free to contribute. Also feel free to suggest new topics.

Here you have some links to my work. Unfortunately, my master's thesis is written in Portuguese (as you may have noticed, English is not one of my talents). The article is paid for, but I believe you can find a free version by searching Google.

-  [Master's thesis](https://repositorio.unicamp.br/Busca/Download?codigoArquivo=489487) - PDF File
-  [Article: Optimal Rectangular Partitions](https://onlinelibrary.wiley.com/doi/abs/10.1002/net.10058)

## Building

- Windows: open `VSFiles/Mestrado.vcxproj` in Visual Studio 2022 and build Release x64.
- Linux: `make` (g++ or clang++), which produces `build/linux/Mestrado`.

### Optional: Gurobi

The residual MILP needs [Gurobi](https://www.gurobi.com) 13.0 and the `GUROBI_HOME` environment variable pointing to its installation. The builds above do not use it.

- Windows: build the ReleaseGurobi or DebugGurobi x64 configuration.
- Linux: `make USE_GUROBI=1`, which produces `build/linux-gurobi/Mestrado`.

These builds fail when Gurobi is not found. At run time, if the MILP is enabled but its solver or license is missing, the program prints a warning and runs without it. On Linux the Gurobi library must be present for the program to start.

The Branch & Bound does not call the MILP yet.

## Usage

    Mestrado <instance file> <configuration file> [options]

| Option | Description |
|---|---|
| `--sol <file>` | Solution file. Default: `<instance>.<search>.sol.json` |
| `--tree <file>` | Branch & Bound tree file. Default: `<instance>.<search>.tree.json` |
| `--trace <file>` | Execution trace file. Default: `<instance>.<search>.trace.jsonl` |
| `--lp <file>` | Writes the linear program to the file and exits without solving |
| `--watch <ids>` | Records in the trace the lagrangian cost of these variables at each pricing while they are priced out, e.g. `157491,222621` |
| `--set <key>=<value>` | Overrides a configuration value; repeatable. E.g. `--set lagrangian.maxIterations=500` |
| `--version` | Prints the version and exits |
| `--help` | Prints the usage and exits |

Instances are in `Instances/`; configuration parameters are described in [Configuration Parameters](Configuration.md). The default file names carry instance and search, so several runs can share a folder.

## Output

The console shows a short summary of the run. The complete execution trace, the solution and the Branch & Bound tree are written to files, described in [Output Files](OUTPUT.md).
  
One more important information. Although this code was originally written in C++ using [Standard Template Library](https://en.wikipedia.org/wiki/Standard_Template_Library) in an old version of [emacs editor](https://www.gnu.org/software/emacs/) in the late 90s, it was adapted to run in Microsoft Visual Studio 2022:tm:.
