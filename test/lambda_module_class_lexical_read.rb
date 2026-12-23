# A class a lambda opens in a module body, called where it is made, is the
# one a later bare read in that body names, ahead of a top-level class of
# the name.
class Options
  def self.k = :top
end
module Retry
  -> { class Options
    def self.k = :inner
  end }.call
  X = Options
  def self.get = Options.k
end
p Retry::X, Retry::X.k, Retry.get, Options.k, Retry::Options
