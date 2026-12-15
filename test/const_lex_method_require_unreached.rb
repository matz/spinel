module Runner
  def self.run
    Suite.suites.each do |suite|
      suite.run_one(missing, {})
    end
  end

  class Suite
    @@suites = []
    def self.suites = @@suites
    def self.run_one(reporter, options = {})
      new.run
    end

    def self.inherited(klass)
      super
    end
  end

  class Test < Suite
    def run
      send(@name.to_sym)
    end
  end
end
at_exit { Runner.run }

module Outer
  class Target
  end
end

def go
  require_relative "fixtures/const_lex_method_require/refused_inner"
  Outer::Inner::User.new
end

puts "loaded"
