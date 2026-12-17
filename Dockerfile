# Two stages: a big "kitchen" where I cook the program, and a tiny "plate"
# that only carries the finished program. The kitchen is thrown away.

# ---------- Stage 1: build and test ----------
# The official gcc image already has the C compiler inside.
# A fixed version (14.2), so the build is the same on every computer.
FROM gcc:14.2 AS build

# Make the folder /app and work inside it
WORKDIR /app

# Copy only what the build needs (not the whole repository)
COPY blackjack.c test_blackjack.c ./

# Run all the C tests FIRST. If one fails, this line fails,
# and Docker stops: a broken coach never becomes an image.
RUN gcc -Wall -Wextra -o test_blackjack test_blackjack.c && ./test_blackjack

# Compile the real program.
# -static puts every library inside the program itself, so it can run
# in the empty "scratch" image below, where there are no libraries at all.
RUN gcc -O2 -static -o blackjack blackjack.c

# ---------- Stage 2: the final image ----------
# scratch = a completely empty image. No shell, no tools, nothing to attack.
# The whole image is just our one program (under 1 MB).
FROM scratch

# A version label I can read with: docker inspect blackjack:1.0
ARG VERSION=1.0
LABEL version="${VERSION}" \
      description="Blackjack coach: total, basic-strategy advice and bust risk"

# Take only the finished program from the build stage
COPY --from=build /app/blackjack /blackjack

# Do not run as root. 65534 is the user "nobody".
USER 65534:65534

# Starting the container starts the coach. Whatever I write after the image
# name in docker run (for example: 9 A 7) is passed to it as arguments.
ENTRYPOINT ["/blackjack"]
