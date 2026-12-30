// Gives the site what it measures each version with and no file of the repository holds as it is now, made as the site is
// built, each as a module, by the version's name, such as sonic-advance/c:
// - virtual:port-maps, its port map, made from its code (tools/portmap.mjs);
// - virtual:progress, what its recordings come to, added up from each one's results (tools/lib/progress.mjs).
// The ones the repository keeps are written by main some hours after what they're made from (#2774, #2781), and a card's
// numbers are the code's and the recordings' own.
import { currentProgress } from '../../tools/lib/progress.mjs';
import { proofVersions } from '../../tools/lib/proof-files.mjs';
import { currentPortMap } from '../../tools/portmap.mjs';

const MODULES = new Map([['virtual:port-maps', currentPortMap], ['virtual:progress', currentProgress]].map(([name, make]) => [`\0${name}`, make]));

/** @returns {import('astro').AstroIntegration} */
export default function portMaps() {
  return {
    name: 'dreamports-port-maps',
    hooks: {
      'astro:config:setup': ({ updateConfig }) => {
        updateConfig({
          vite: {
            plugins: [{
              name: 'dreamports-port-maps',
              resolveId: (id) => (MODULES.has(`\0${id}`) ? `\0${id}` : undefined),
              load: (id) => {
                const make = MODULES.get(id);
                return make && `export default ${JSON.stringify(Object.fromEntries(proofVersions().map((version) => [version, make(version)])))};`;
              },
            }],
          },
        });
      },
    },
  };
}
