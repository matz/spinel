# An IO::X read beside a File class of the program's own returns the
# builtin's constant, as File::Constants is IO's.
module App
  class File
    RDONLY = 99
  end
  p File::RDONLY
  begin
    p IO::RDONLY
  rescue NameError => e
    puts e.message
  end
end
