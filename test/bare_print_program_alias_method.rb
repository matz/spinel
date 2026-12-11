# A print the program defines by alias_method is its own: a bare call to it
# is given no $_
class Bar
  def text = "ok"
  alias_method :print, :text
  def run = print
end
p Bar.new.run
