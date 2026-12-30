module Kit
  class Mid < Base
    include Helper
    STEP = 4

    def self.again(name, old)
      alias_method(name, old)
    end
  end
end
