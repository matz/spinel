# --emit-rbs writes a superclass that is a core exception, which has no class
# of the program's, so the RBS class is an Exception as it is in Ruby.
class AppError < RuntimeError
  def code = 42
end
module Store
  class Missing < ::KeyError; end
end
Base = StandardError
class Wrapped < Base; end
class Gone < Errno::ENOENT; end
class Late < AppError; end
begin
  raise Late, "x"
rescue AppError => e
  p e.code
end
p Store::Missing.superclass
p Wrapped.superclass
p Gone.superclass
p Late.superclass
class Unknown < NoMethodError; end
p Unknown.superclass
