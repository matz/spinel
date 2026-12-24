class F2 < StandardError
  def initialize; super("m"); freeze; end
end
class F3 < F2; def setd; @d = 1; end; end
begin; F3.new.setd; p :no_error; rescue => e; p e.class; end
