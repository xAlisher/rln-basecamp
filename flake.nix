{
  description = "delivery_node_ui: this Basecamp's Logos Messaging node and its RLN memberships (Basecamp app, backend:module)";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  inputs = {
    # The builder rev logos-blockchain-ui builds its backend:module app with (runs on Basecamp 0.4.x).
    logos-module-builder.url = "github:logos-co/logos-module-builder/a648b359eea0ac15f9928be825f3842caf5b1c13";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";

    # delivery_module at v0.4.2, the version Basecamp 0.4.2 installs: getAvailableNodeInfoIDs, getNodeInfo,
    # collectOpenMetricsText and getConnectionStatus as read here (the manifest still accepts >=0.4.0).
    # Dependencies, keyed by module name: the builder reads each one's LIDL contract and generates
    # the typed modules().<name> client. Pinned to what Basecamp 0.4.0 installs from the catalog:
    # delivery_module 0.4.0, and the rln_module rev that release pins (0.20.0).
    delivery_module.url = "github:logos-co/logos-delivery-module/v0.4.2";
    rln_module.url = "github:logos-co/logos-rln-module/3ecb3ee35697700d90d9b1d004cfd5c2e2064358";
    # rln_lez_module 6.3.0 (LEZ v0.4.1), what Basecamp 0.4.1 installs: wallet_status gives the payer's
    # public key, from which the app derives the initial key a first transfer must name.
    rln_lez_module.url = "github:logos-co/logos-rln-lez-module/215be96";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosQmlModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      excludeSystems = [ "x86_64-windows" ];
    };
}
