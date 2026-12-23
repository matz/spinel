# Leaving ensure pops only its own exception. The jump already left
# the enclosing rescue, whose exception must not reappear in $!.
def override_retry
  i = 0
  tries = 0
  while i < 2
    i += 1
    p $!
    begin
      raise "outer" if i == 1
    rescue
      begin
        tries += 1
        retry if tries == 1
      ensure
        puts "ensure"
        redo
      end
    end
  end
  p $!
end

def override_raise
  raise "first"
rescue
  begin
    raise "second"
  ensure
    return 99
  end
end

override_retry
p $!
p override_raise
p $!
