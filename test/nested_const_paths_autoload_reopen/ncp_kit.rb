module NcpKit
  module Inner
    autoload :Lazy, "ncp_kit/lazy"
  end
end

module ::NcpKit::Inner
  autoload :RootLazy, "ncp_kit/root_lazy"
end
