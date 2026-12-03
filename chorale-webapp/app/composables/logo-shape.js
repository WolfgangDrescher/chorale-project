// The build id keeps a browser from reading the shapes out of a favicon it cached before a deploy.
export function useLogoShape() {
    const { app } = useRuntimeConfig();
    return (id) => `/favicon.svg?v=${app.buildId}#${id}`;
}
