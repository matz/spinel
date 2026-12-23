# spinel: not-cruby -- CRuby runs the hooks below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A feature hook that does more than its super, which the mixin cannot run: NotImplementedError where the
# statement runs. One that only calls super, or one a removal took away, is quiet.
module Plain
  def self.append_features(base)
    super
  end
  def a = :a
end
K = Class.new do
  include Plain
end
p K.new.a

module Noisy
  def self.append_features(base)
    $noisy = base
    super
  end
end
begin
  K2 = Class.new do
    include Noisy
  end
rescue NotImplementedError => e
  puts e.message
end

module Gone
  def self.append_features(base)
    $hook = true
  end
  def m = :m
end
if ARGV.size < 5
  class << Gone
    remove_method :append_features
  end
end
class C4
  include Gone
end
p $hook, C4.include?(Gone)

module Kept
  def self.append_features(base)
    $kept = true
  end
end
if ARGV.size > 5
  class << Kept
    remove_method :append_features
  end
end
begin
  class C5
    include Kept
  end
rescue NotImplementedError => e
  puts e.message
end
