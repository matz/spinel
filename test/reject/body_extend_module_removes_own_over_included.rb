# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method-body extend of a module that removes its own method over one it
# includes: the copies would keep the removed method, where CRuby's lookup
# goes on to the included module's method.
module M; def y; 1; end; end
module W; include M; def y; 2; end; remove_method :y; end
class C
  def self.activate
    extend W
    nil
  end
end
C.activate
p C.y
