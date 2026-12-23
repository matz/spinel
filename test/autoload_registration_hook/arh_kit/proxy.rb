module ArhKit
  class Proxy
    def method_missing(name, *args) = Object.const_get(name)
  end
end
