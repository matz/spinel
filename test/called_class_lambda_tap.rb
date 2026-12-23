class Options
  def self.k = :top
end
module Retry
  -> { class Options
    def self.k = :inner
  end }.call.tap { }
  X = Options
end
p Retry::X, Retry::X.k, Options.k
class Host
  proc { module Opt; def self.k = :host; end }.call.tap { p :ran }
  Y = Opt
end
p Host::Y, Host::Y.k
