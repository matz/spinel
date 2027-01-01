require_relative "makebt"
def capture_frames
  TraceFrames.frames
end

frames = capture_frames
p frames.class
p frames.all? { |frame| frame.is_a?(String) }
p frames.none? { |frame| frame.include?("cext_invoke") || frame.include?("cext_backtrace") }
p frames.empty? || frames.any? { |frame| frame.include?("capture_frames") }
frames << "marker"
p capture_frames.include?("marker")
