# ArkWeb incremental workspace reuse

This support is connected to both entries: the blue-zone `build_tpc.sh` and the
yellow-zone `build.sh` behind the joint workspace's `build_arkweb.sh` link. The
normal commands stay unchanged:

```bash
./build_arkweb.sh rk3568_64 -t w -A
./build_arkweb.sh -t p musl_64 -j 16
```

Incremental reuse is enabled by default. Pass `-no-incremental` to run the
original full build flow instead: the SDK installer runs as before, GN is
invoked directly, the generated Ninja rules are restored to their original
form, and no snapshot is written. HAP dependencies are still synced by
content, which only preserves timestamps of unchanged files and does not
affect a normal build.

```bash
./build_arkweb.sh -t p musl_64 -no-incremental
```

The same fallback happens automatically: when the workspace would need a
private mount namespace but `bubblewrap` is missing or cannot create one, the
helper reports it and reruns the original full build flow.

## Preparing and transferring a warmed workspace

Run a successful full HAP build with the updated entry before exporting a
snapshot. Transfer source and the entire `src/out` from the same snapshot.
Preserve output nanosecond modification times, symbolic links and Ninja state,
for example with `cp -a`, `rsync -a`, or GNU tar's pax format. Copying only the
product directory omits the SDK identity and portable Hvigor dependencies.

The full build records:

- `src/out/<product>/.incremental-workspace.json`: original logical root,
  actual inputs of both build stages, source content fingerprints, original
  input times and selected toolchain fingerprints.
- `src/out/.sdk-install-identity.json`: identities of the archives selected by
  the original SDK installer and of the installer itself.
- `src/out/.sdk-archive-hashes.json`: local metadata cache for archive hashes.
- `src/out/.incremental-hvigor`: the workspace's existing wrapper and project
  dependencies, used as a private cache when entering the mapped workspace.

On the receiving Linux host, run the same command from the copied workspace.
`bubblewrap` and user namespaces must be available. The helper maps this
physical workspace to the original logical path in a private mount namespace,
preserving absolute compiler commands, dependency paths and debug paths. An
occupied original path is covered only inside this process. Other workspaces
and the host's original directory remain accessible in their own namespaces.
If the original root is a symbolic link to a retained job, its name is recreated
as a directory in the private parent before binding the current workspace.
The host link and the retained job are left unchanged, including when two
physical workspaces use the same logical root concurrently.

Before the first build of a transferred instance, the helper verifies selected
tools and compares input content, type, executable status and link targets.
Identical inputs regain their recorded times; modified inputs are made visible
to Ninja even if a transfer preserved their old modification times. Missing
files remain missing. Ninja databases, command hashes and output times are
never patched. Restore state belongs to each physical instance; subsequent
normal edits retain normal Ninja timestamp semantics.

## SDK and generated build files

Archive ctime cannot survive copying. `prepare_sdk.py` uses archive SHA-256
identities and checks required installed components before reusing an SDK.
Changes to the installer or archives, or missing components, run the original
installer. No SDK installer or prebuilt payload is patched. The generated Rust
toolchain alias uses a relative link to this workspace's SDK.

`prebuilts/ohos-sdk/linux/<version>` is a build product, not checkout content:
the installer extracts it from the SDK archives. It is therefore never required
by the completeness check. The installer also derives its `src/ohos_sdk`
version directory from the largest directory that already exists, so on a fresh
checkout it can name the directory after the previous version. The helper copies
the components under the version the package declares, which is the directory
the HAP action consumes.

NDK, product configuration and prebuild metadata generators retain unchanged
file content and times. GN generation is reused only while formatted arguments,
GN's recorded dependencies, Git revisions, date and relevant compiler
environment match. Native Ninja generator rules remain enabled. Real source,
configuration, SDK and version changes still cause the required work.

There are two logical Ninja stages and three actual calls: buildflags, mojom,
and the HAP target. All three matter when measuring a no-change build. Both
entries seal a snapshot after `w` and `p`; the `build.sh` entry also seals
after `p` because that target produces the HAP through the same action.

Unit-test builds seal the same snapshot. `coreut`, `allut`, `smokeut`,
`preciseut`, `testtools` and the explicit
`arkweb/build/unittests:*` targets all cover the `arkweb_test_targets` group,
so a HAP build and a unit-test build share one input set: a workspace warmed by
either command can reuse the other, and a single unit-test target still
reuses the transferred timestamps. The seal records the union of the HAP and
unit-test inputs, because neither target set contains the other; a graph that
predates the unit-test group falls back to sealing only the targets it defines.
Because `arkweb_test=true` changes the GN arguments, alternating HAP and
unit-test builds in one output directory regenerate the graph and rebuild; use
`-o <dir>` to keep a dedicated unit-test output directory.

## Regression tests

From the joint workspace root:

```bash
python3 -m unittest discover -s src/arkweb/build/tests -p 'test_incremental*.py' -v
```

The tests cover stable generation, real input changes, missing outputs,
depfiles, Hvigor invocation and failure propagation, GN freshness, SDK archive
identity for both installers, product argument parsing and actual Ninja/CC
relocation, and single/concurrent reuse of a symbolic-link root.
Namespace tests use bubblewrap. Permission helper tests
belong to the Chromium repository and run independently:

```bash
python3 -m unittest discover -s src/third_party/ohos_nweb_hap -p test_add_kernel_permission.py -v
```

The first successful seal and the first transfer perform content verification
and have additional cost. A no-change build is not guaranteed when Git versions,
date, configuration, environment or toolchains actually change. Old snapshots
without a manifest can recover their old root only when the generated
toolchain.ninja contains agreeing absolute SDK and resource-rejectlist roots.
This path preserves old commands but cannot restore unknown source timestamps;
the first successful full build records a new baseline. The regression tests
exercise an old graph without a manifest, conflicting roots and absent out.

A missing out directory follows the normal clean-build entry and creates no
workspace mapping. The seven SDK archives and the project-pinned Node/Hvigor
dependencies remain prerequisites; this helper does not synthesize missing
payloads. Old snapshots without SDK identity may invoke the original SDK
installer once, and snapshots without the private Hvigor cache need the normal
project dependency preparation. These real preparation costs are not evidence
of unnecessary C/C++ rebuilding.
