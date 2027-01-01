# The file that loads is required again after it raised, and loads again.
begin
  require_relative "load_in_a_file_retried_lib/parent"
rescue RuntimeError
  retry
end
