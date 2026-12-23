# append_features whose super stands in a begin/ensure runs, and the
# module is mixed in where the super runs
module Other
  def self.append_features(base)
    puts "other #{base}"
    begin
      super
    ensure
      puts "after super"
    end
  end
  def o = :o
end
module Feature
  include Other
end
p Feature.include?(Other)

module Late
  def self.append_features(base)
    begin
      puts "body #{base}"
    ensure
      super
    end
  end
  def l = :late
end
class K
  include Late
end
p K.new.l

# a hook that may write its parameter in an expression before its super
module Hooks
  def append_features(base)
    self.instance_variable_set(:@seen, 7)
    ARGV.size > 99 && (base = nil)
    super
  end
end
module M
  self.extend Hooks
  def m = :m
end
class C
  include M
end
p M.instance_variable_get(:@seen), C.new.m
