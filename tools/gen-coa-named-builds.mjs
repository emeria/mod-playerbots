// Writes the named builds of the 21 CoA classes into an SQL update for playerbots_coa_named_builds
// (emeria/coa-home-server#134). The builds are Ascension Sidekick's sample builds, as the friends' site keeps them
// in site/pages/data/builds.json of emeria/coa-home-server.
//
//   node tools/gen-coa-named-builds.mjs <out.sql> [builds.json]
//
// out.sql: a new file under data/sql/playerbots/updates/ each time the builds change (the server runs an update
// file once), named like 2026_11_30_02_coa_named_builds.sql.
// builds.json: ../coa-home-server/site/pages/data/builds.json by default.
//
// A build's key is its id on the site ("tinker/invention/leveling"), which GmPanel sends with
// ".playerbots coa build <key>". Its specialization id is not in builds.json: it is the specialization of
// CoaLevelBuildData.h whose level build shares the most talents with it. The tool stops, and writes nothing, when
// a class is unknown, a key is not lower-case letters, digits, '-' and '/', or a specialization can't be told.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const repo = join(dirname(fileURLToPath(import.meta.url)), '..');

// Class ids 12 to 32, in the order of CoaClassNames (CoaSpecialization.cpp).
export const CLASSES = ['Barbarian', 'Witch Doctor', 'Felsworn', 'Witch Hunter', 'Stormbringer', 'Knight of Xoroth',
  'Guardian', 'Templar', 'Bloodmage', 'Ranger', 'Chronomancer', 'Necromancer', 'Pyromancer', 'Cultist', 'Starcaller',
  'Sun Cleric', 'Tinker', 'Venomancer', 'Reaper', 'Primalist', 'Runemaster'];
export const classId = (name) => (CLASSES.indexOf(name) < 0 ? 0 : 12 + CLASSES.indexOf(name));

/** ":2609t1:5979t2:" as [[2609, 1], [5979, 2]]. */
export function talentsOf(game) {
  return [...String(game ?? '').matchAll(/(\d+)t(\d+)/g)].map((m) => [Number(m[1]), Number(m[2])]);
}

/** The level builds of CoaLevelBuildData.h: "class:spec" to the set of its entries. */
export function levelBuilds(header) {
  const bySpec = new Map();
  for (const m of header.matchAll(/\{(\d+), (\d+), \d+, \d+, (\d+), \d+\}/g)) {
    const key = `${m[1]}:${m[2]}`;
    if (!bySpec.has(key)) bySpec.set(key, new Set());
    bySpec.get(key).add(Number(m[3]));
  }
  return bySpec;
}

/** The specialization of `cls` whose level build shares the most talents with these, or 0 when two tie or none does. */
export function specOf(cls, talents, bySpec) {
  const scores = [...bySpec].filter(([key]) => key.startsWith(`${cls}:`))
    .map(([key, set]) => [Number(key.split(':')[1]), talents.filter(([id]) => set.has(id)).length])
    .sort((a, b) => b[1] - a[1]);
  if (!scores.length || !scores[0][1] || (scores[1] && scores[1][1] === scores[0][1])) return 0;
  return scores[0][0];
}

/** The rows of the table. Throws an Error that names every build that can't be written. */
export function rows(items, bySpec) {
  const problems = [], out = [], seen = new Set();
  // A guide build takes the specialization of the leveling build with the same class and spec name when there is
  // one: a short guide build can share few talents with any level build.
  const named = new Map();
  const check = (it) => {
    if (!/^[a-z0-9/-]{1,96}$/.test(it.id ?? '')) return `${it.id}: the key is not lower-case letters, digits, - and /`;
    if (seen.has(it.id)) return `${it.id}: listed twice`;
    if (!classId(it.cls)) return `${it.id}: unknown class ${it.cls}`;
    if (!talentsOf(it.game).length) return `${it.id}: no talents`;
    return '';
  };
  for (const pass of ['leveling', 'other']) {
    for (const it of items) {
      if ((it.kind === 'leveling') !== (pass === 'leveling')) continue;
      const problem = check(it);
      if (problem) { problems.push(problem); continue; }
      seen.add(it.id);
      const nameKey = `${it.cls}/${it.spec}`;
      const spec = (pass === 'other' && named.get(nameKey)) || specOf(classId(it.cls), talentsOf(it.game), bySpec);
      if (!spec) { problems.push(`${it.id}: can't tell its specialization`); continue; }
      if (pass === 'leveling') named.set(nameKey, spec);
      out.push({
        key: it.id, cls: classId(it.cls), spec, specName: it.spec, name: it.name, author: it.author ?? '',
        roles: (it.roles ?? []).join(', '), talents: talentsOf(it.game).map(([id, rank]) => `${id}:${rank}`).join(','),
      });
    }
  }
  if (problems.length) throw new Error(problems.join('\n'));
  return out.sort((a, b) => a.cls - b.cls || a.spec - b.spec || a.key.localeCompare(b.key));
}

const quote = (s) => `'${String(s).replace(/\\/g, '\\\\').replace(/'/g, "''")}'`;

export function sql(list, source) {
  const values = list.map((r) => `(${[quote(r.key), r.cls, r.spec, quote(r.specName), quote(r.name), quote(r.author), quote(r.roles), quote(r.talents)].join(', ')})`);
  return [
    '-- CoA home (emeria/coa-home-server#134): named builds for the CoA classes, given to a bot with',
    `-- ".playerbots coa build <key>". Ascension Sidekick's sample builds (https://ascensionsidekick.com), ${source}.`,
    "-- Written by tools/gen-coa-named-builds.mjs: don't edit by hand, run the tool again into a new file.",
    '-- talents: "<Character Advancement entry>:<last rank>" with commas between them.',
    'CREATE TABLE IF NOT EXISTS `playerbots_coa_named_builds` (',
    '    `build_key` VARCHAR(96) NOT NULL,',
    '    `class` TINYINT UNSIGNED NOT NULL,',
    '    `spec` SMALLINT UNSIGNED NOT NULL,',
    "    `spec_name` VARCHAR(64) NOT NULL DEFAULT '',",
    "    `name` VARCHAR(96) NOT NULL DEFAULT '',",
    "    `author` VARCHAR(96) NOT NULL DEFAULT '',",
    "    `roles` VARCHAR(96) NOT NULL DEFAULT '',",
    '    `talents` TEXT NOT NULL,',
    '    PRIMARY KEY (`build_key`),',
    '    KEY `class` (`class`)',
    ') ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;',
    '',
    'DELETE FROM `playerbots_coa_named_builds`;',
    'INSERT INTO `playerbots_coa_named_builds` (`build_key`, `class`, `spec`, `spec_name`, `name`, `author`, `roles`, `talents`) VALUES',
    `${values.join(',\n')};`,
    '',
  ].join('\n');
}

function main([outArg, buildsArg]) {
  if (!outArg) throw new Error('usage: node tools/gen-coa-named-builds.mjs <out.sql> [builds.json]');
  const buildsPath = resolve(buildsArg ?? join(repo, '..', 'coa-home-server', 'site', 'pages', 'data', 'builds.json'));
  const data = JSON.parse(readFileSync(buildsPath, 'utf8'));
  const bySpec = levelBuilds(readFileSync(join(repo, 'src', 'Ai', 'Class', 'Coa', 'CoaLevelBuildData.h'), 'utf8'));
  const list = rows(data.items ?? data, bySpec);
  writeFileSync(resolve(outArg), sql(list, `${list.length} builds${data.fetched ? `, copied ${data.fetched}` : ''}`));
  console.log(`${list.length} builds for ${new Set(list.map((r) => r.cls)).size} classes written to ${resolve(outArg)}`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  try { main(process.argv.slice(2)); } catch (e) { console.error(e.message); process.exit(1); }
}
