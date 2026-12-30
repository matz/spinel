# A folded interpolated backtick alias grafted by class_eval flips the
# user-backtick lowering gate so backtick literals call the aliased method.
class BacktickGrafted
  def runner(cmd) = "grafted:#{cmd}"
  class_eval 'alias :"#{"`"}" :runner'
  def go = `world`
end
puts BacktickGrafted.new.go
