module Kit
  class Base
    def self.also(name, old)
      alias_method(name, old)
    end

    def size = 1
  end
end
