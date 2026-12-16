# A reopened IO method can invoke the same block twice.
class IO
  def twice
    yield
    yield
  end
end
$stdout.twice { puts "hi" }
