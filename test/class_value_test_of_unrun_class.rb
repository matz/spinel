# A call on a class value that is answered class by class (const_defined?
# and const_get of a name written out) in a program with a class whose
# definition did not run: no value is that class, and the call asks nothing
# of it. The read of its name raises CRuby's NameError.
module CvuKit
  if ARGV.size > 5
    module Gone
      N = 1
    end
    class GoneToo; end
  end
  module Here
    AVAILABLE = :yes
  end
  class Bare; end
end

def pick(name) = Object.const_get(name)

def ask(k)
  if !k.const_defined?(:AVAILABLE) || k::AVAILABLE
    p k
  end
  p k.const_get(:AVAILABLE)
rescue NameError => e
  puts e.message
end

ask(pick("CvuKit::Here"))
ask(pick("CvuKit::Bare"))
begin
  p CvuKit::Gone
rescue NameError => e
  puts e.message
end
