# A file required at two sites that sit in one top-level statement, the
# branches of an `if` (one of them in a block), and at no site of its own at
# the top level, is loaded by whichever site runs first; loaded there, it is
# the program's as a file required once is: a module's `included` hook gives
# the including class its accessors, and the class's methods read them. A
# require whose path only the run knows, in a method the loaded file itself
# defines, cannot run that file first, and does not unsettle it.
def measure(label)
  puts "measure #{label}"
  yield
end
prof = ARGV.include?("--prof")
if prof
  measure("require repl") { require_relative "load_required_in_both_branches_lib/repl" }
else
  require_relative "load_required_in_both_branches_lib/repl"
end
r = Shell::REPL.new
r.show
Shell.set_prompt { "prompt#{@n}> " }
r.show
p Shell::REPL.prompt_proc.class
