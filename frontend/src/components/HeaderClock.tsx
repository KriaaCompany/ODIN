import { useState, useEffect } from 'react';
import { Clock } from 'lucide-react';

export default function HeaderClock() {
  const [timeStr, setTimeStr] = useState(
    new Date().toISOString().split('T')[1].substring(0, 8)
  );

  useEffect(() => {
    const timer = setInterval(() => {
      setTimeStr(new Date().toISOString().split('T')[1].substring(0, 8));
    }, 1000);
    return () => clearInterval(timer);
  }, []);

  return (
    <div className="flex items-center gap-2 text-xs font-mono font-semibold text-[#f8fafc]">
      <Clock className="w-3.5 h-3.5 text-[var(--color-info)]" />
      <span>{timeStr} UTC</span>
    </div>
  );
}
