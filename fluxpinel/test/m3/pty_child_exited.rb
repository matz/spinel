require "pty"
p PTY::ChildExited.superclass, PTY::ChildExited.instance_method(:status).name
def show
  yield
rescue PTY::ChildExited => e
  p e.class, e.message, e.status
end
show { raise PTY::ChildExited }
show { raise PTY::ChildExited, "gone" }
show { raise PTY::ChildExited.new("made") }
p PTY::ChildExited.new.message
