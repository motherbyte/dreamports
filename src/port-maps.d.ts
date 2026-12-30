// Each version's port map, by its name, such as sonic-advance/c (src/integrations/port-maps.mjs).
declare module 'virtual:port-maps' {
  const portMaps: Record<string, unknown>;
  export default portMaps;
}
// What each version's recordings come to, by its name.
declare module 'virtual:progress' {
  const progress: Record<string, unknown>;
  export default progress;
}
