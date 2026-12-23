"""Dipper native Metal framebuffer mode for kernel and payload builds."""
import os


def framebuffer_mode():
    # Keep direct scanout opt-in during Maps regression testing.
    option = os.environ.get("MI8_METAL_ZERO_COPY", "0")
    if option not in ("0", "1"):
        raise SystemExit("MI8_METAL_ZERO_COPY must be 0 or 1")
    return "2" if option == "1" else "1"


def composition_args(args):
    """Keep surfaces in the CA renderer for the experimental scanout path."""
    option = os.environ.get("MI8_CA_COMPOSE", "0")
    if option not in ("0", "1"):
        raise SystemExit("MI8_CA_COMPOSE must be 0 or 1")
    if option == "0":
        return args
    if framebuffer_mode() != "2":
        raise SystemExit("MI8_CA_COMPOSE requires MI8_METAL_ZERO_COPY=1")
    names = ("caenv=CA_DISABLE_DETACHED=", "caenv=CA_FORCE_DOUBLE_BUFFERING=")
    return [a for a in args if not a.startswith(names)] + [n + "1" for n in names]


if __name__ == "__main__":
    print(framebuffer_mode())
