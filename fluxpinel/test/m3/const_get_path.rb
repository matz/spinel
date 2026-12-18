# Module#const_get takes a path String: each segment is read in the module
# before it, and a leading :: starts from Object.

class M
  class T; end
  V = 1
  module N; Q = 7; end
end
class Base; BX = 5; end
class Sub < Base; end

def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

t { Object.const_get("M::T") }
t { Object.const_get("::M::T") }
t { Object.const_get("M::N::Q") }
t { M.const_get("N::Q") }
t { M.const_get("::M::T") }
t { M.const_get("::T") }
t { M.const_get("T") }
t { Object.const_get("M::Z") }
t { Object.const_get("Q::T") }
t { Object.const_get("M::V") }
t { Object.const_get("M::V::X") }
t { Object.const_get("M::V::X::Y") }
t { Object.const_get("M::String") }
t { Object.const_get("M::T::String") }
t { Object.const_get("M::T", false) }
t { Object.const_get("::M::T", false) }
t { Object.const_get("M::Z", false) }
t { Object.const_get("M::String", false) }
t { Object.const_get("String", false) }
t { M.const_get("T", false) }
t { M.const_get("N::Q", false) }
t { M.const_get("String", false) }
t { M.const_get("String") }
t { Sub.const_get("BX") }
t { Sub.const_get("BX", false) }
t { Sub.const_get("Sub::BX") }
t { Object.const_get("Sub::BX") }
t { Object.const_get("Sub::BX", false) }
t { Object.const_get(:"M::T") }
t { Object.const_get("") }
t { Object.const_get("M::") }
t { Object.const_get("::") }
t { Object.const_get("M::::T") }
t { Object.const_get("M::t") }
t { Object.const_get("m::T") }
t { Object.const_get("Zz::t") }
t { Object.const_get(:M) }

# a constant of Encoding that no read has made yet, and non-ASCII names
t { Encoding.const_get("UTF_8", false) }
t { Object.const_get("Encoding::ISO_8859_1", false).name }
Ä = 7
class Öl; Ü = 9; end
t { Object.const_get("Ä") }
t { Object.const_get(:Ä) }
t { Object.const_get("Öl::Ü") }
t { Object.const_get("ä") }
t { Object.const_get("Öl::ü") }

# a builtin class nested in a builtin ancestor
class SubThread < Thread; end
t { Object.const_get("SubThread::Queue") }
t { Object.const_get("SubThread::Queue", true) }
t { Object.const_get("SubThread::Queue", false) }
t { SubThread.const_get("Queue") }
t { SubThread::Queue }
t { SubThread::Nope }
class SubThread; t { Queue }; end
