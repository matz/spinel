module Kit
  class Extra
    def self.third(name, old)
      alias_method(name, old)
    end
  end
end
