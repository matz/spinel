# An IO::X read beside `class App::File` returns the builtin's
# constant, as File::Constants is IO's.
module App; end
class App::File
  RDONLY = 99
end
module App
  p File::RDONLY
  begin
    p IO::RDONLY
  rescue NameError => e
    puts e.message
  end
end
