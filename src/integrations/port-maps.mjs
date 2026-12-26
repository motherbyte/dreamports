// Gives the site each version's port map, made from its code as the site is built (tools/portmap.mjs), as the module
// virtual:port-maps: { <version>: <port map> }, such as sonic-advance/c. The ones the repository keeps are written by
// main some hours after the code (#2774), and a card's numbers are the code's own.
import { proofVersions } from '../../tools/lib/proof-files.mjs';
import { currentPortMap } from '../../tools/portmap.mjs';

const NAME = 'virtual:port-maps', LOADED = `\0${NAME}`;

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
              resolveId: (id) => (id === NAME ? LOADED : undefined),
              load: (id) => (id === LOADED ? `export default ${JSON.stringify(Object.fromEntries(proofVersions().map((version) => [version, currentPortMap(version)])))};` : undefined),
            }],
          },
        });
      },
    },
  };
}
