# A `module` header over a constant that holds a class or a value, or a
# `class` header over one that holds a module or a value, raises TypeError
# where it stands, before its body runs.
module M
  class Klass; end
  module Mod; end
  A = "Module"
  B = 1
  C = nil
  D = true
end

def try
  yield
  puts "no raise"
rescue TypeError => e
  puts e.message.lines.first.chomp
  puts e.message.lines.size
end

$ran = []
try { module M::Klass; $ran << :klass; end }
try { module M::A; end }
try { module M::B; end }
try { module M::C; end }
try { module M::D; end }
try { class M::Mod; $ran << :mod; end }
try { class M::B; end }
p $ran

module M::Mod
  def self.hi; "hi"; end
end
class M::Klass
  def hi; "klass hi"; end
end
p M::Mod.hi
p M::Klass.new.hi
p M::C

# a path header over a private constant reads it through its scope
module Box
  module Hidden; end
  class HiddenK; end
  private_constant :Hidden, :HiddenK
  module Hidden
    def self.ok; :ok; end
  end
end
begin
  module Box::Hidden; $ran << :hidden; end
  puts "no raise"
rescue NameError => e
  puts e.message
end
begin
  class Box::HiddenK; end
  puts "no raise"
rescue NameError => e
  puts e.message
end
p $ran

# a header in a lambda made after the definition
reopen = -> { module M::B; end }
begin
  reopen.call
  puts "no raise"
rescue TypeError => e
  puts e.message.lines.first.chomp
end
