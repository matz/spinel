# The same question as the "API errors" report of errors.rb, with a block
# that runs once for each row. It works, but the native code calls the
# interpreter for each row.

report "API errors (block)" do
  where { |row| row["path"].start_with?("/api/") && row["status"] >= 400 }.size
end
