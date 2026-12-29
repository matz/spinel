# M's Base comes from a file two conditional autoloads name, and another module, N, has a Base of its own: the read of
# the superclass finds M's Base once its file has run. It raised NameError, as if N's were the only Base.
module N
  class Base
    def hi = "N::Base"
  end
end

module M
  autoload :Base, File.expand_path("superclass_autoloaded_twice_other_namespace/base", __dir__) if ARGV.empty?
  class Kid < Base
  end
end
p M::Kid.new.hi, M::Kid.superclass, N::Base.new.hi

module Never
  autoload :Late, File.expand_path("superclass_autoloaded_twice_other_namespace/base", __dir__) if ARGV.any?
end

module Apart
  begin
    class Kid < Base
    end
  rescue NameError => e
    p e.message
  end
end
p defined?(Apart::Kid)
