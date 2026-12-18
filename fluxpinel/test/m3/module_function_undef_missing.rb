module M
  include Kernel
  undef_method :puts
  begin
    module_function :puts
  rescue NameError => e
    p e.message
  end
end
p M.respond_to?(:puts)
module N
  include Comparable
  begin
    module_function :nope
  rescue NameError => e
    p e.message
  end
end
p N.respond_to?(:nope)
module N4
  include Comparable
  module_function :puts
end
p N4.respond_to?(:puts)
module K2
  def k2 = :k2
end
module N5
  include K2
  undef_method :k2
  begin
    module_function :k2
  rescue NameError => e
    p e.message
  end
end
