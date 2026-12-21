{
  description = "rln_ui: RLN membership status for Logos Messaging (Basecamp app, backend:module)";

  nixConfig = {
    extra-substituters = [ "https://cache.nix.logos.co/public" ];
    extra-trusted-public-keys = [ "public:l4HrXgL4nw246+LBh2SOJyhz64BoGegOYLheT/iIAPU=" ];
  };

  inputs = {
    # The builder intents_module itself builds with (logos-intents-module 76b1901, what the
    # experiments Basecamp on 0.4.1 ships): its backend glue answers intents_module's deliver()
    # for an app that `provides` an intent (here rln.membership.get).
    logos-module-builder.url = "github:logos-co/logos-module-builder/c1572d8fab858151e2547c752a856dc96215c290";
    logos-intents-module.url = "github:logos-co/logos-intents-module/76b1901b9dd6d76991ba58c1bdae78708354a8b8";
    logos-intents-module.inputs.logos-module-builder.follows = "logos-module-builder";
    nix-bundle-lgx.url = "github:logos-co/nix-bundle-lgx";

    # Dependencies, keyed by module name: the builder reads each one's LIDL contract and generates
    # the typed modules().<name> client. Pinned to what Basecamp 0.4.0 installs from the catalog:
    # delivery_module 0.4.0, and the rln_module rev that release pins (0.20.0).
    delivery_module.url = "github:logos-co/logos-delivery-module/v0.4.0";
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
    };
}
