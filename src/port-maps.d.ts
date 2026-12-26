// Each version's port map, by its name, such as sonic-advance/c (src/integrations/port-maps.mjs).
declare module 'virtual:port-maps' {
  const portMaps: Record<string, unknown>;
  export default portMaps;
}
