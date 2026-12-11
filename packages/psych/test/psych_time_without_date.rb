# Time timestamp scalars load cleanly without requiring "date", while
# unpermitted Date scalars still raise Psych::DisallowedClass.
require "psych"

p Psych.safe_load("t: 2025-01-06T10:00:00+02:00", permitted_classes: [Time])
p Psych.unsafe_load("t: 2025-01-06T10:00:00.5Z")
begin
  Psych.safe_load("d: 2025-01-06", permitted_classes: [])
rescue Psych::DisallowedClass => e
  puts "#{e.class}: #{e.message}"
end
