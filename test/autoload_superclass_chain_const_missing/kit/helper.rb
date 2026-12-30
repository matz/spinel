module Kit
  module Helper
    def help = "help"

    def self.other(name, old)
      alias_method(name, old)
    end
  end
end
