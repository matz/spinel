module App
  module Errno
    class EACCES < StandardError; end
  end
  begin
    raise Errno::EACCES
  rescue => e
    puts e.class
  end
  begin
    raise ::Errno::EACCES
  rescue => e
    puts e.class
  end
end
