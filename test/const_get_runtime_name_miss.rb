# const_get by a run-time name on a class held in a variable answers from the
# class's own lookup; a nested name of another module is a NameError.
module M
  class N; end
end

module Admin
  class User; end
end

class Base
  class Part; end
  def part(name) = self.class.const_get(name)
end

class Derived < Base; end

class Object
  class Shared; end
end

def get(k, name) = k.const_get(name)
def get_inherit(k, name) = k.const_get(name, true)

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message} #{e.name.inspect} #{e.receiver.inspect}"
end

[M, Admin, String, Comparable, Object, Kernel].each do |k|
  [:N, "User", :Shared].each do |name|
    try { get(k, name) }
    try { get_inherit(k, name) }
  end
end

try { get(Derived, :Part) }
try { Derived.new.part(:Part) }
try { Derived.new.part(:N) }
try { get(M, :Part).new }
