# `include Kernel` in Object's body changes nothing (Kernel is among
# Object's ancestors already): what a later reopening of Object adds
# answers only from where it runs.
class Object
  include Kernel
end
include Kernel if ARGV.size > 99
class Object
  begin
  rescue StandardError
    include Kernel
  end
end
module Late
  private def then; :late_then; end
  def hi = :late
end
p(nil.then { |x| x.inspect })
p 5.respond_to?(:hi), 5.respond_to?(:bye)
class Object; include Late; end
p 5.respond_to?(:hi), 5.hi
class Object; def bye = :bye; end
p 5.respond_to?(:bye), "s".bye
p Object.include?(Kernel), Object.ancestors.count(Kernel)
