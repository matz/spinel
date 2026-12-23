# A class opened in a literal lambda or proc called in a module body is the
# module's constant, even where a top-level class has the same name.
class Options
end
module Retry
  -> { class Options
    def kind = :inner
  end }.call
  X = Options
end
p Retry::X
p Retry::X.new.kind
p Retry.const_defined?(:Options, false)
class Plan; end
module Steps
  proc { class Plan; end }.call
  Y = Plan
end
p Steps::Y
p Steps::Y == Plan
module Idle
  -> { class Options; end }
  Z = Options
end
p Idle::Z
p Idle.const_defined?(:Options, false)

# A header in a lambda the called literal only makes does not run.
class Settings; def self.n = :top; end
module Again
  -> { -> { class Settings; def self.n = :inner; end } }.call
  X = Settings
end
p Again::X.n
p defined?(Again::Settings)
