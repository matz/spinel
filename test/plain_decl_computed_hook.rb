# A hook added by a name the program computes, ahead of a class whose body
# only declares: it runs at the class's header, before either def.
$log = []
class Watched; end
hook = :define_singleton_method
hook.to_proc.call(Watched, :inherited) { |k| $log << (k.new.tag rescue :none) }

class Kid < Watched
  def tag = :early
  def tag = :late
end
p $log, Kid.new.tag
