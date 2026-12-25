# A later body of the superclass that writes the constant has not run when an
# earlier read does: the read raises until then.
class A; end

module Outer
  class K < A
    def self.path = self::X
    def path = self.class::X
  end
end

def try
  p yield
rescue NameError => e
  p e.class, e.message, e.name
end

try { Outer::K.path }
try { Outer::K.new.path }

class A; X = :a; end

try { Outer::K.path }
try { Outer::K.new.path }
