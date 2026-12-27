# a module whose append_features or prepend_features leaves it out brings no constant into a reopened class
module Locks
  LOCK_EX = "not included"
  def self.append_features(base); end
end
module Pre
  LOCK_SH = "not prepended"
  def self.prepend_features(base); end
end
module Single
  LOCK_NB = "not included"
  class << self
    def append_features(base); end
  end
end
module Told
  LOCK_UN = "included"
  def self.included(base); end
end
class File
  include Locks
  prepend Pre
  include Single
  include Told
  def self.ex = LOCK_EX
  def self.sh = LOCK_SH
  def self.nb = LOCK_NB
  def self.un = LOCK_UN
end
p File.ex, File.sh, File.nb, File.un
