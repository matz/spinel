# A module's own extend_object, prepend_features or append_features under a
# condition the run decides, with no other def of the name in the program:
# the mixin runs it (and then extended, prepended or included) where the def
# ran, mixing nothing in, and mixes the module in where it did not.
module Refused
  if ARGV.empty?
    def self.extend_object(base)
      puts "refused #{base}"
    end
  end
  def self.extended(base) = p([:extended, base])
  def gone = :gone
end
class A
  extend Refused
end
p A.respond_to?(:gone)

module Pre
  if ARGV.empty?
    def self.prepend_features(base)
      puts "pre #{base}"
    end
  end
  def pm = :pm
end
class B
  prepend Pre
end
p B.ancestors.include?(Pre), B.new.respond_to?(:pm)

module Inc
  unless ARGV.size > 99
    def self.append_features(base)
      puts "inc #{base}"
    end
  end
  def im = :im
end
class C
  include Inc
end
p C.include?(Inc)

module Kept
  if ARGV.size > 99
    def self.extend_object(base)
      puts "never"
    end
  end
  def kept = :kept
end
class D
  extend Kept
end
p D.kept
