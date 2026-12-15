module Runner
  def self.run
    Suite.suites.each do |suite|
      suite.run_one(Object.new, {})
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
      @@suites << klass
    end
  end
end
at_exit { Runner.run }

module Outer
  class Target
    def self.reason(status) = "outer #{status}"
    def kind = "outer"
  end
end

def go
  require_relative "fixtures/const_lex_method_require/inner"
end

go
puts Outer::Target.reason(1)
puts Outer::Target.new.kind
