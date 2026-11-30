# A call before a class's own later def, of a name a module's def brings
# where a raise ahead of it in a rescued begin cuts it short, in a class
# with method_missing: where neither def has run, method_missing answers,
# as CRuby's does; where the module's has, the module's def.

module GoneMM; end
module KeptMM; end
class Missing
  include GoneMM
  def method_missing(n, *a) = [:mm, n, a]
end
class Found
  include KeptMM
  def method_missing(n, *a) = [:mm, n, a]
end
begin
  z = [(raise "x" if ARGV.empty?), (module GoneMM; def which(a = 0) = [1, a]; end; 0)]
rescue
end
begin
  z = [(raise "x" if ARGV.size > 3), (module KeptMM; def which(a = 0) = [1, a]; end; 0)]
rescue
end
p Missing.new.which, Missing.new.which(4), Found.new.which, Found.new.which(4)
class Missing; def which(a = 0) = [2, a]; end
class Found; def which(a = 0) = [2, a]; end
p Missing.new.which, Missing.new.which(4), Found.new.which, Found.new.which(4)
