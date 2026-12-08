class First
  def before = :before
  raise "stop" if [1].size > 0
  def first_after = :bad
end
