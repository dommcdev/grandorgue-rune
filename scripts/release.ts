#!/usr/bin/env bun
/** `bun scripts/release.ts 0.2.0`: bump the version, commit, tag, push and
 * draft a GitHub release. The tag starts .github/workflows/release.yml, which
 * builds the AppImage, attaches it to the draft and publishes the release, so
 * install.sh never finds a latest release without an AppImage.
 */
import { $ } from 'bun';
import { readFile, writeFile } from 'node:fs/promises';

const version = process.argv[2]?.replace(/^v/, '');
if (!version || !/^\d+\.\d+\.\d+(-[\w.]+)?$/.test(version)) {
  console.error('Usage: bun scripts/release.ts <version>   (for example 0.2.0)');
  process.exit(1);
}
const tag = `v${version}`;
if ((await $`git status --porcelain`.text()).trim()) throw new Error('Commit or stash your changes first.');
if ((await $`git branch --show-current`.text()).trim() !== 'main') throw new Error('Release from main.');
if ((await $`git tag --list ${tag}`.text()).trim()) throw new Error(`${tag} already exists.`);

async function replace(path: string, pattern: RegExp, value: string) {
  const text = await readFile(path, 'utf8');
  if (!pattern.test(text)) throw new Error(`No version found in ${path}.`);
  await writeFile(path, text.replace(pattern, value));
}
await replace('app/Cargo.toml', /^version = "[^"]*"/m, `version = "${version}"`);
await replace('app/Cargo.lock', /(name = "grandorgue"\nversion = )"[^"]*"/, `$1"${version}"`);

await $`git commit -am ${`Released ${tag}`}`;
await $`git tag ${tag}`;
await $`git push origin main ${tag}`;
await $`gh release create ${tag} --draft --title ${`GrandOrgue Rune ${tag}`} --generate-notes`;
console.log(`Drafted ${tag}. The Release workflow attaches the AppImage and publishes it:`);
console.log((await $`gh repo view --json url -q .url`.text()).trim() + '/actions/workflows/release.yml');
