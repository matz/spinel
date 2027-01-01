# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def probe_label = [:wrapped, super]
end

class Example
  prepend Wrapper

  if ARGV.length == 1
    def probe_label = :one
  elsif ARGV.length == 2
    def probe_label = :two
  end

  def self.change
    define_method(:probe_label) { :changed }
  end
end

obj = Example.new
p (obj.probe_label rescue :missing)
Example.change
p obj.probe_label
