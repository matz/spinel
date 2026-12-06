# The file required at two sites in the branches of one `if` (one of them in
# a block), as load_required_in_both_branches.rb, with the condition true: the
# site in the block runs and loads it, and the module's `included` hook gives
# the including class its accessors there too.
def measure(label)
  puts "measure #{label}"
  yield
end
prof = !ARGV.include?("--no-prof")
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
