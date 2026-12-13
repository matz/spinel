module AdmcOuter
  class Inner
    def self.register(name)
      define_method(name) { 42 }
    end
  end
end
