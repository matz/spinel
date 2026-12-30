# User-defined attr_writer, attr_reader, private, and module_eval prevent
# desugar_protocol_readers from rewriting the corresponding calls.
$log = []

class W
  def self.attr_writer(*names)
    $log << [:writer, names]
  end
  attr_accessor :to_s
end

class Pr
  def self.private(*names)
    $log << [:priv, names]
  end
  private attr :to_s
end

class Rd
  def self.attr_reader(*names)
    $log << [:reader, names]
  end
  attr_reader :to_s
end

class Custom
  def module_eval
    $log << :custom_meval
    yield
  end
end

class Runner
  def method_missing(m, *a)
    $log << [:mm, m, a]
  end
  def run
    Custom.new.module_eval { attr :to_s }
  end
end

class Ok
  attr :to_s
  def initialize(s) = @to_s = s
end

r = Runner.new
r.run
p $log
p Runner.instance_methods(false).sort
p r.to_s.start_with?("#<Runner:")
ok = Ok.new("still_desugared")
p [ok.to_s, "#{ok}"]
