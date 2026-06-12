import cv2
import argparse

def probe_cameras(max_index: int = 5) -> list[int]:
    found = []
    for i in range(max_index):
        cap = cv2.VideoCapture(i, cv2.CAP_DSHOW)
        if cap.isOpened():
            ok, _ = cap.read()
            if ok:
                found.append(i)
                print(f"  [index {i}] OK - camera available")
            else:
                print(f"  [index {i}] opens but no frame (may be in use)")
            cap.release()
        else:
            print(f"  [index {i}] not available")
    return found

def preview(index: int):
    cap = cv2.VideoCapture(index, cv2.CAP_DSHOW)
    if not cap.isOpened():
        print(f"Cannot open camera {index}.")
        return
    print(f"Showing camera {index}. Press 'q' to quit.")
    while True:
        ok, frame = cap.read()
        if not ok:
            print("Failed to read frame.")
            break
        cv2.imshow(f"Camera {index} - press q to quit", frame)
        if (cv2.waitKey(1) & 0xFF) == ord("q"):
            break
    cap.release()
    cv2.destroyAllWindows()

def main():
    parser = argparse.ArgumentParser(description="Camera probe utility.")
    parser.add_argument("--index", type=int, default=None,
                        help="Preview a specific camera index instead of probing all.")
    parser.add_argument("--max", type=int, default=5,
                        help="How many indices to probe (default 5).")
    args = parser.parse_args()

    if args.index is not None:
        preview(args.index)
    else:
        print(f"Probing camera indices 0–{args.max - 1} ...\n")
        found = probe_cameras(args.max)
        print(f"\nFound {len(found)} camera(s) at index(es): {found}")
        if len(found) > 1:
            print("\nPreviewing each camera for 3 seconds so you can identify the external one:")
            for i in found:
                cap = cv2.VideoCapture(i, cv2.CAP_DSHOW)
                cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
                cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
                print(f"  Showing index {i} — press 'q' to move to next")
                while True:
                    ok, frame = cap.read()
                    if not ok:
                        break
                    cv2.putText(frame, f"Camera index {i}  (press q for next)",
                                (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0, 255, 0), 2)
                    cv2.imshow("Camera probe", frame)
                    if (cv2.waitKey(1) & 0xFF) == ord("q"):
                        break
                cap.release()
                cv2.destroyAllWindows()
        elif found:
            print(f"\nOnly one camera found. Using index {found[0]}.")

if __name__ == "__main__":
    main()
