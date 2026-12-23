# super from a const_added reaches the builtin, which takes a block and
# does nothing, after a require of a feature too.

require "monitor"

module Own
  def self.const_added(name) = p(super(name) {})
  A = 1
end
p Own.send(:const_added, :x)
Own.const_added(:y)

module Bare
  def self.const_added(name) = p(super {})
  A = 1
end

module Passed
  def self.const_added(name) = p(super(name, &proc {}))
  A = 1
end

# a wrong count of arguments is an ArgumentError, as for a method
module Counted
  def self.const_added(*args)
    args.first == :none ? super() : super(*args)
  end
end
[[:none], [:two, 2]].each do |args|
  Counted.send(:const_added, *args)
rescue ArgumentError => e
  p e.message
end
module Plain; end
[[], [1, 2]].each do |args|
  Plain.send(:const_added, *args)
rescue ArgumentError => e
  p e.message
end

module Prepended
  def const_added(name)
    p [:prepended, name]
    p(super(name) {})
  end
end
Module.prepend(Prepended)
module Late; end
