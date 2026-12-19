class Todo
  def self.retried = "fails b"
end
$fails = ($fails || 0) + 1
raise "fails once" if $fails == 1
