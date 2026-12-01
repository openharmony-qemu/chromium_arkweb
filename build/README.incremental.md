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

Run a successful build with the updated entry before exporting a snapshot.
Both entries record the actual successful Ninja targets, including native-only
builds (`-t n`); HAP packaging is not required for a native baseline. Transfer
source and the entire `src/out` from the same snapshot.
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
tools. After NDK/glue/CEF preparation and before GN/Ninja, it compares input
content, type, executable status and link targets. This order also covers
identical public/glue headers recreated after a fresh checkout.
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

NDK and public headers are copied only when their contents or permissions
change. Glue generation and formatting still run when required; final identical
files retain their previous times. Product configuration and prebuild metadata
generators also retain unchanged file content and times. GN generation is reused only while formatted arguments,
GN's recorded dependencies, Git revisions, date and relevant compiler
environment match. Native Ninja generator rules remain enabled. Real source,
configuration, SDK and version changes still cause the required work.

There are two logical Ninja stages and three actual calls: buildflags, mojom,
and the HAP target. All three matter when measuring a no-change build. An
unchanged HAP request reuses its final GN graph; changed GN inputs still run
discovery before regenerating the prebuild list. A
single-target request still builds that target and does not replace a full HAP
snapshot. Both entries seal a snapshot for the targets that actually succeeded.

Initial capture reads supported Ninja dependency databases directly, falls back
to Ninja for unsupported formats, and includes retained ACTION depfiles. Input
fingerprinting and restoration use process batches; independent SDK archives are
verified concurrently. Content checks still cover C/C++, GN, templates, JSON and
other recorded inputs, including changes transferred with preserved times.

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
the first successful build records a new baseline.

A missing out directory follows the normal clean-build entry and creates no
workspace mapping. The seven SDK archives and the project-pinned Node/Hvigor
dependencies remain prerequisites; this helper does not synthesize missing
payloads. Old snapshots without SDK identity may invoke the original SDK
installer once, and snapshots without the private Hvigor cache need the normal
project dependency preparation. These real preparation costs are not evidence
of unnecessary C/C++ rebuilding.
