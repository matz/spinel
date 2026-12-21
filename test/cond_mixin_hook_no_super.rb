# A module's own extend_object, append_features or prepend_features under a
# condition the run decides, calling no super: where its def ran, extend,
# include and prepend call it and then the after hook, and mix nothing in.
module Refused
  if ARGV.empty?
    def self.extend_object(base)
      puts "refused #{base}"
    end
  end
  def self.extended(base) = puts("extended #{base}")
  def gone = :gone
end
class A
  extend Refused
end
p A.respond_to?(:gone)

module NoInc
  if ARGV.empty?
    def self.append_features(base)
      puts "append #{base}"
    end
  end
  def self.included(base) = puts("included #{base}")
  def gone = :gone
end
class B
  include NoInc
end
p B.new.respond_to?(:gone)

module NoPre
  if ARGV.empty?
    def self.prepend_features(base)
      puts "prepend #{base}"
    end
  end
  def gone = :gone
end
class C
  prepend NoPre
end
p C.new.respond_to?(:gone), C.ancestors.first
