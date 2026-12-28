$log = []
def bump(tag)
  $log << tag
  tag
end

module M1
  def self.append_features(base)
    super
    base.class_exec(puts("arg")) { puts "body" }
  end
end

class C1
  include M1
end

module M2
  def self.append_features(base)
    super
    base.class_exec(x = bump("a"), bump("b")) do
      $log << "body:#{x}"
      def greet
        :hi
      end
    end
  end
end

class C2
  include M2
end

module M3
  def self.included(base)
    base.module_exec(k1: bump("kw1"), k2: base.name) do
      $log << "kwbody"
    end
  end
end

class C3
  include M3
end

module M4
  def self.prepend_features(base)
    super
    base.class_exec(bump("empty_params")) { || $log << "empty_body" }
    base.class_exec(bump("only_arg")) {}
  end
end

class C4
  prepend M4
end

module M5
  def self.append_features(base)
    super
    base.class_exec(bump("outer")) do
      base.class_exec(bump("inner")) do
        $log << "nested"
      end
    end
  end
end

class C5
  include M5
end

puts C2.new.greet
p $log
