# Kernel#global_variables: the globals the program writes and the
# supported builtin ones, as Symbols. The order is the compiler's own,
# so this compares by inclusion and by a sorted subset.
p $later_global
p global_variables.include?(:$later_global)
$later_global = 1
$foo_global = 2
alias $bar_global $foo_global
gv = global_variables
p gv.include?(:$foo_global)
p gv.include?(:$bar_global)
p gv.include?(:$stdout)
p gv.include?(:$stdin)
p gv.include?(:$stderr)
p gv.include?(:$0)
p gv.include?(:$PROGRAM_NAME)
p gv.include?(:$,)
p gv.include?(:$/)
p gv.include?(:$LOAD_PATH)
p gv.include?(:$not_written_global)
p gv.all? { |s| s.is_a?(Symbol) }
p gv.uniq.size == gv.size
p (gv & [:$stdout, :$foo_global, :$bar_global, :$not_written_global]).sort
p Kernel.global_variables.include?(:$foo_global)
p self.global_variables.include?(:$foo_global)
p send(:global_variables).include?(:$bar_global)

class GlobalVariablesProbe
  def names = global_variables
end
p GlobalVariablesProbe.new.names.include?(:$foo_global)

gv << :$bogus_global
p global_variables.include?(:$bogus_global)
p $bar_global
