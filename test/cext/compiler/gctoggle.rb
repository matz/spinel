require_relative "gctoggle"
GC.enable
begin
  p GCToggle.disable
  p GCToggle.disable
  p GC.enable
  p GCToggle.enable
  p GC.disable
  p GCToggle.enable
  p GCToggle.enable
ensure
  GC.enable
end
